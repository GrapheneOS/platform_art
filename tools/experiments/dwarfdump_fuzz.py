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

"""In-process differential fuzz harness for dwarfdump.py targeting the entire ELF."""

import gc
import os
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path
from typing import List

# Ensure we can import dwarfdump
sys.path.append(os.path.dirname(os.path.abspath(__file__)))

import dwarfdump

try:
  import atheris
except ImportError:
  print("Atheris not installed. Please run: pip install atheris")
  sys.exit(1)


TOOLCHAIN = {
  "x86_64": "x86_64-linux-gnu",
  "i386": "i686-linux-gnu",
  "riscv64": "riscv64-linux-gnu",
  "arm": "arm-linux-gnueabihf",
  "aarch64": "aarch64-linux-gnu",
}


def generate_assembly_code(arch: str, cfi_directives: List[str], add_nops: bool = False) -> str:
  nop_instruction = "nop"
  ret_instruction = "bx lr" if arch == "arm" else "ret"

  if not cfi_directives:
    all_cfi_directives = [".cfi_startproc", ".cfi_endproc"]
    return f"""
    .text
    .globl _start
_start:
    {nop_instruction}
    {chr(10).join(all_cfi_directives)}
    {ret_instruction}
"""

  functions = []
  for i, directive in enumerate(cfi_directives):
    func_name = f"func_{i}"

    processed_directives = []
    if add_nops:
      processed_directives.append(directive)
      processed_directives.append(nop_instruction)
    else:
      processed_directives = [directive]

    all_cfi_directives = [".cfi_startproc", *processed_directives, ".cfi_endproc"]

    function_code = f"""
    .globl {func_name}
{func_name}:
    {nop_instruction}
    {chr(10).join(all_cfi_directives)}
    {ret_instruction}
"""
    functions.append(function_code)

  start_function = f"""
    .text
    .globl _start
_start:
    {nop_instruction}
    {ret_instruction}
"""

  return start_function + "".join(functions)


def compile_and_link(
  code: str,
  arch_info: tuple[str, str],
  temp_dir: Path,
  suffix: str,
  extra_linker_options: List[str] = [],
) -> Path:
  arch, toolchain_prefix = arch_info
  source_file = temp_dir / f"test_{arch}{suffix}.s"
  source_file.write_text(code)

  output_file = temp_dir / f"test_{arch}{suffix}"
  cflags_list = ["-g"]

  compiler = "clang-19"
  if arch == "aarch64":
    cflags_list.append("-mbranch-protection=none")
  extra_args = ["-nostdlib", *extra_linker_options]

  compile_command = [
    compiler,
    f"--target={toolchain_prefix}",
    *cflags_list,
    str(source_file),
    "-o",
    str(output_file),
    *extra_args,
  ]

  result = subprocess.run(compile_command, check=False, capture_output=True, text=True)
  if result.returncode != 0:
    raise RuntimeError(f"Compilation failed: {result.stderr}")
  return output_file


def get_expr_cases():
  cases = []
  skip_list = (0x9A, 0x9E, 0x9F, 0xA0, 0xA4, 0xA6, 0xA7, 0xA9, 0xF2)
  for opcode_val in range(256):
    if opcode_val in skip_list:
      continue

    def code_generator(arch: str, add_nops: bool, op=opcode_val) -> str:
      cfi_directives = []
      dw_cfa_expression = 0x10
      reg = 1
      reg_uleb = [reg]
      expr = [op] + [0x30] * 15
      expr_len_uleb = [len(expr)]
      escape_args_expr = [dw_cfa_expression, *reg_uleb, *expr_len_uleb, *expr]
      cfi_directives.append(".cfi_escape " + ", ".join(f"0x{b:02x}" for b in escape_args_expr))
      return generate_assembly_code(arch, cfi_directives, add_nops)

    cases.append(
      {
        "generator": code_generator,
        "suffix": f"_expr_{opcode_val:02x}",
        "extra_linker_options": [],
        "add_nops": True,
      }
    )
  return cases


def get_cfi_cases():
  cases = []
  for opcode_val in range(256):
    if opcode_val == 0x01:
      continue

    def code_generator(arch: str, add_nops: bool, op=opcode_val) -> str:
      cfi_directives = []
      instr = [op] + [0x00] * 15
      if op == 0x0B:
        instr = [0x0A, 0x0B] + [0x00] * 14
      cfi_directives.append(".cfi_escape " + ", ".join(f"0x{b:02x}" for b in instr))
      return generate_assembly_code(arch, cfi_directives, add_nops)

    cases.append(
      {
        "generator": code_generator,
        "suffix": f"_cfi_{opcode_val:02x}",
        "extra_linker_options": [],
        "add_nops": False,
      }
    )
  return cases


def generate_seeds(output_dir: Path):
  output_dir.mkdir(parents=True, exist_ok=True)
  with tempfile.TemporaryDirectory() as temp_dir_str:
    temp_dir = Path(temp_dir_str)
    cases = get_expr_cases() + get_cfi_cases()
    for i, case in enumerate(cases):
      for arch, toolchain in TOOLCHAIN.items():
        try:
          code = case["generator"](arch, add_nops=case["add_nops"])
          suffix = f"{case['suffix']}_{i}"
          elf_file = compile_and_link(
            code, (arch, toolchain), temp_dir, suffix, case["extra_linker_options"]
          )
          dest = output_dir / f"seed_{arch}{suffix}"
          shutil.copy(elf_file, dest)
          print(f"Generated seed: {dest}")
        except Exception as e:
          print(f"Failed to generate seed for arch={arch} case={case['suffix']}: {e}")


def generate_seeds_if_needed(corpus_dir: Path):
  """Generates seed corpus if it is empty."""
  if not corpus_dir.exists() or not any(corpus_dir.iterdir()):
    print(f"Corpus empty or missing. Generating seeds in {corpus_dir}...")
    try:
      generate_seeds(corpus_dir)
    except Exception as e:
      print(f"Warning: Failed to generate seeds: {e}")
  else:
    print(f"Using existing seeds in {corpus_dir}")


def TestOneInput(data: bytes) -> None:
  if len(data) < 52 or data[0:4] != b"\x7fELF" or data[5] != 1:
    return
  try:
    _test_one_input(data)
  finally:
    gc.collect()


def _test_one_input(data: bytes) -> None:
  # Write mutated ELF bytes to a temporary file
  with tempfile.NamedTemporaryFile(suffix=".o", delete=False) as tmp_file:
    tmp_file.write(data)
    tmp_file_path = tmp_file.name

  llvm_failed = False
  llvm_stdout = ""
  llvm_stderr = ""
  try:
    # Run llvm-dwarfdump
    res = subprocess.run(
      ["llvm-dwarfdump-19", "--debug-frame", tmp_file_path],
      capture_output=True,
      check=False,
      timeout=10,
    )
    if res.returncode < 0 or res.returncode in (134, 139):
      try:
        os.unlink(tmp_file_path)
      except OSError:
        pass
      return
    llvm_failed = res.returncode != 0
    llvm_stdout = res.stdout.decode("utf-8", errors="replace")
    llvm_stderr = res.stderr.decode("utf-8", errors="replace")
  except subprocess.TimeoutExpired as e:
    llvm_failed = True
    llvm_stdout = ""
    llvm_stderr = f"llvm-dwarfdump timed out after 10s: {e}"
  except FileNotFoundError:
    print("Error: llvm-dwarfdump-19 not found in path.", file=sys.stderr)
    sys.exit(1)

  our_failed = False
  our_lines = []
  try:
    # Run our tool
    for line in dwarfdump.read_dwarf(tmp_file_path):
      our_lines.append(line)
  except (dwarfdump.DwarfError, dwarfdump.ElfError):
    our_failed = True
  except (IndexError, ValueError, struct.error, AssertionError, KeyError):
    # These are also considered expected parsing failures for invalid DWARF/ELF
    our_failed = True
  finally:
    # Clean up temp file
    try:
      os.unlink(tmp_file_path)
    except OSError:
      pass

  if our_failed:
    if not llvm_failed and "error:" not in llvm_stderr:
      print(
        "FAIL: dwarfdump.py raised exception, but llvm-dwarfdump succeeded.",
        file=sys.stderr,
      )
      print(f"LLVM stdout:\n{llvm_stdout}", file=sys.stderr)
      print(f"LLVM stderr:\n{llvm_stderr}", file=sys.stderr)
      raise RuntimeError("Success/Failure mismatch: Our failed, LLVM succeeded")
    return

  if llvm_failed or "error:" in llvm_stderr:
    return

  llvm_lines = llvm_stdout.splitlines()
  mismatch = dwarfdump.DwarfDump.compare_output(llvm_lines, our_lines)
  if mismatch:
    expected, actual, diff_index = mismatch
    expected_context = "\n".join(
      f"{'->' if i == diff_index else '  '} {line}" for i, line in enumerate(expected)
    )
    actual_context = "\n".join(
      f"{'->' if i == diff_index else '  '} {line}" for i, line in enumerate(actual)
    )
    print("FAIL: Output mismatch", file=sys.stderr)
    if llvm_stderr:
      print(f"LLVM stderr:\n{llvm_stderr}", file=sys.stderr)
    print(
      f"=== Expected (llvm-dwarfdump) ===\n{expected_context}",
      file=sys.stderr,
    )
    print(f"=== Actual (dwarfdump.py) ===\n{actual_context}", file=sys.stderr)
    raise RuntimeError("Output mismatch")


def main() -> None:
  project_root = Path(os.path.dirname(os.path.abspath(__file__)))
  corpus_dir = project_root / "corpus"

  for arg in sys.argv[1:]:
    if not arg.startswith("-"):
      path = Path(arg)
      if path.is_dir():
        corpus_dir = path
        break

  # Generate seeds at startup if needed
  generate_seeds_if_needed(corpus_dir)

  # Ensure corpus directory is in sys.argv if no other corpus is specified
  has_corpus_arg = False
  for arg in sys.argv[1:]:
    if not arg.startswith("-"):
      # Check if it is a file or dir
      has_corpus_arg = True
      break
  if not has_corpus_arg:
    sys.argv.append(str(corpus_dir))

  atheris.instrument_all()
  atheris.Setup(sys.argv, TestOneInput)
  atheris.Fuzz()


if __name__ == "__main__":
  main()
