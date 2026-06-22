#!/usr/bin/env python3
#
# Copyright 2026 Google LLC
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#     http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

"""In-process differential fuzz harness for readelf.py."""

import gc
import io
import os
import subprocess
import sys
import tempfile
import traceback

# Ensure we can import readelf
sys.path.append(os.path.dirname(os.path.abspath(__file__)))

import readelf

try:
  import atheris
except ImportError:
  print("Atheris not installed. Please run: pip install atheris")
  sys.exit(1)


def TestOneInput(data: bytes) -> None:
  if len(data) < 16:
    return
  our_lines = []
  try:
    _test_one_input(data, our_lines)
  finally:
    gc.collect()


def _test_one_input(data: bytes, our_lines: list) -> None:
  our_failed = False
  our_error = None

  try:
    # Run our parser in-process
    f = io.BytesIO(data)
    elf = readelf.ElfFile(f)

    writer = readelf.FormattedWriter()
    our_lines.extend(readelf.dump_elf_header(elf))
    our_lines.extend(readelf.dump_section_headers(elf))
    our_lines.extend(readelf.dump_program_headers(elf, writer))
    our_lines.extend(readelf.dump_section_to_segment_mapping(elf))

  except readelf.NonELFError:
    # Not an ELF, skip
    return
  except readelf.ElfError as e:
    our_failed = True
    our_error = e
  except Exception as e:
    # Unexpected crash!
    print(f"CRASH in our parser: {type(e).__name__}: {e}", file=sys.stderr)
    traceback.print_exc(file=sys.stderr)
    # We want Atheris to report this
    raise e

  # Run llvm-readelf-19
  with tempfile.NamedTemporaryFile(suffix=".o", delete=False) as tmp_file:
    tmp_file.write(data)
    tmp_file_path = tmp_file.name

  llvm_failed = False
  llvm_stdout = ""
  llvm_stderr = ""

  try:
    res = subprocess.run(
      ["llvm-readelf-19", "--headers", tmp_file_path],
      capture_output=True,
      check=False,
      timeout=5,
    )
    if res.returncode < 0 or res.returncode in (134, 139):
      return
    llvm_failed = res.returncode != 0
    llvm_stdout = res.stdout.decode("utf-8", errors="surrogateescape")
    llvm_stderr = res.stderr.decode("utf-8", errors="surrogateescape")
  except subprocess.TimeoutExpired:
    return
  except Exception as e:
    print(f"Failed to run llvm-readelf-19: {e}", file=sys.stderr)
    raise e
  finally:
    try:
      os.unlink(tmp_file_path)
    except OSError:
      pass

  # Differential check
  if our_failed:
    # If we failed (ElfError), LLVM should also have failed or printed errors/warnings.
    if not llvm_failed and "error:" not in llvm_stderr:
      # We failed but LLVM succeeded without errors!
      print(
        "FAIL: readelf.py raised ElfError, but llvm-readelf succeeded.",
        file=sys.stderr,
      )
      print(f"Our error: {our_error}", file=sys.stderr)
      print(f"LLVM stdout:\n{llvm_stdout}", file=sys.stderr)
      print(f"LLVM stderr:\n{llvm_stderr}", file=sys.stderr)
      raise RuntimeError("Success/Failure mismatch: Our failed, LLVM succeeded")
    return

  if llvm_failed:
    # We succeeded but LLVM failed!
    # Sometimes llvm-readelf fails on corrupted ELFs that we might have partially parsed.
    # But if we didn't raise ElfError, it means we thought it was fully valid.
    # So this is a mismatch.
    print("FAIL: readelf.py succeeded, but llvm-readelf failed.", file=sys.stderr)
    print(f"LLVM stderr:\n{llvm_stderr}", file=sys.stderr)
    print("Our output:\n" + "\n".join(our_lines), file=sys.stderr)
    raise RuntimeError("Success/Failure mismatch: LLVM failed, Our succeeded")

  # Both succeeded, compare output
  our_stdout = "\n".join(our_lines)
  our_lines = our_stdout.splitlines()
  llvm_lines = llvm_stdout.splitlines()

  # Remove empty lines at the end of both outputs
  while llvm_lines and not llvm_lines[-1].strip():
    llvm_lines.pop()
  while our_lines and not our_lines[-1].strip():
    our_lines.pop()

  if len(llvm_lines) != len(our_lines):
    print(
      f"FAIL: Output line count mismatch. LLVM: {len(llvm_lines)}, Ours: {len(our_lines)}",
      file=sys.stderr,
    )
    if llvm_stderr:
      print(f"LLVM stderr:\n{llvm_stderr}", file=sys.stderr)
    print_diff(llvm_lines, our_lines)
    raise RuntimeError("Output mismatch (line count)")

  for i, (llvm_line, our_line) in enumerate(zip(llvm_lines, our_lines)):
    if llvm_line != our_line:
      print(f"FAIL: Output mismatch at line {i}", file=sys.stderr)
      if llvm_stderr:
        print(f"LLVM stderr:\n{llvm_stderr}", file=sys.stderr)
      print_diff(llvm_lines, our_lines, highlight_index=i)
      raise RuntimeError("Output mismatch")


def print_diff(expected: list, actual: list, highlight_index: int = -1) -> None:
  print("=== Expected (llvm-readelf) ===", file=sys.stderr)
  for i, line in enumerate(expected):
    prefix = "->" if i == highlight_index else "  "
    print(f"{prefix} {line}", file=sys.stderr)
  print("=== Actual (readelf.py) ===", file=sys.stderr)
  for i, line in enumerate(actual):
    prefix = "->" if i == highlight_index else "  "
    print(f"{prefix} {line}", file=sys.stderr)


def main() -> None:
  # Atheris setup
  atheris.instrument_all()
  atheris.Setup(sys.argv, TestOneInput)
  atheris.Fuzz()


if __name__ == "__main__":
  main()
