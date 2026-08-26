#!/usr/bin/env python3
#
# Copyright (C) 2026 The Android Open Source Project
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#      http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

"""Hermetic chroot guest filesystem builder for ART target testing.

Extracts APEXes into a chroot/apex/ directory structure for use in tradefed.
"""

import argparse
from pathlib import Path
import shutil
import subprocess
import tempfile
from typing import List

APEX_RENAMES = {
    "com.android.art.testing": "com.android.art",
    "art_fake_com.android.os.statsd": "com.android.os.statsd",
}

INTERNAL_TEST_LIBS = {
    "libarttest.so",
    "libarttestd.so",
    "libtiagent.so",
    "libtiagentd.so",
}


def is_64_bit(so_file: Path) -> bool:
  with open(so_file, "rb") as f:
    header = f.read(5)
    if header.startswith(b"\x7fELF"):
      return header[4] == 2  # ELFCLASS64
  return False


def get_elf_arch(elf_path: Path) -> str:
  try:
    with open(elf_path, "rb") as f:
      hdr = f.read(20)
      if not hdr.startswith(b"\x7fELF"):
        return "arm64" if is_64_bit(elf_path) else "arm"
      machine = int.from_bytes(hdr[18:20], byteorder="little")
      return {40: "arm", 183: "arm64", 3: "x86", 62: "x86_64", 243: "riscv64"}.get(
          machine, "arm64" if is_64_bit(elf_path) else "arm"
      )
  except Exception:
    return "arm64" if is_64_bit(elf_path) else "arm"


class ChrootBuilder:
  """Builds a chroot guest filesystem by extracting APEXes."""

  def __init__(
      self,
      deapexer: Path,
      debugfs: Path,
      fsck_erofs: Path,
      soong_zip: Path,
  ):
    self.deapexer = deapexer
    self.debugfs = debugfs
    self.fsck_erofs = fsck_erofs
    self.soong_zip = soong_zip

  def extract_apex(self, apex_file: Path, apex_dir: Path) -> None:
    name = apex_file.name.removesuffix(".apex").removesuffix(".capex")
    name = APEX_RENAMES.get(name, name)
    target_dir = apex_dir / name
    target_dir.mkdir(parents=True, exist_ok=True)

    cmd = [
        str(self.deapexer),
        "--debugfs_path",
        str(self.debugfs),
        "--fsckerofs_path",
        str(self.fsck_erofs),
        "extract",
        str(apex_file),
        str(target_dir),
  ]
    subprocess.run(cmd, check=True)

  def copy_so(self, so_file: Path, apex_dir: Path) -> None:
    lib_dir_name = "lib64" if is_64_bit(so_file) else "lib"
    art_dir = apex_dir / "com.android.art"
    if so_file.name in INTERNAL_TEST_LIBS:
      dest = (
          art_dir
          / lib_dir_name
          / "com.android.art"
          / lib_dir_name
          / so_file.name
      )
    else:
      dest = art_dir / lib_dir_name / so_file.name
    dest.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(so_file, dest)

  def copy_bin(self, bin_file: Path, apex_dir: Path) -> None:
    if bin_file.name.startswith("art_") and bin_file.name.endswith("_tests"):
      arch = get_elf_arch(bin_file)
      bin_dir = apex_dir / "com.android.art" / "bin" / "art" / arch
      bin_dir.mkdir(parents=True, exist_ok=True)
      dest = bin_dir / bin_file.name
      shutil.copy2(bin_file, dest)
      return

    bin_dir = apex_dir / "com.android.art" / "bin"
    bin_dir.mkdir(parents=True, exist_ok=True)
    dest = bin_dir / bin_file.name
    shutil.copy2(bin_file, dest)
    if bin_file.name in (
        "dex2oatd64",
        "dex2oatd32",
        "signal_dumper64",
        "signal_dumper32",
        "imgdiag64",
        "imgdiag32",
        "imgdiagd64",
        "imgdiagd32",
    ):
      symlink = bin_dir / bin_file.name[:-2]
      symlink.unlink(missing_ok=True)
      symlink.symlink_to(bin_file.name)

  def copy_jar(self, jar_file: Path, apex_dir: Path, arch: str) -> None:
    dest = apex_dir / "com.android.art" / "bin" / "art" / arch / jar_file.name
    dest.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(jar_file, dest)

  def build(self, out_zip: Path, input_files: List[Path]) -> None:
    with tempfile.TemporaryDirectory() as temp_dir:
      root = Path(temp_dir)
      apex_dir = root / "apex"
      apex_dir.mkdir(parents=True, exist_ok=True)

      arch = "arm64"
      for input_file in input_files:
        if (
            input_file.name.startswith("art_") and input_file.name.endswith("_tests")
        ) or input_file.name.endswith(".so"):
          arch = get_elf_arch(input_file)
          break

      for input_file in input_files:
        if input_file.name.endswith(".apex") or input_file.name.endswith(".capex"):
          self.extract_apex(input_file, apex_dir)
        elif input_file.name.endswith(".so"):
          self.copy_so(input_file, apex_dir)
        elif input_file.name.endswith((".jar", ".dex", ".zip")):
          self.copy_jar(input_file, apex_dir, arch)
        else:
          self.copy_bin(input_file, apex_dir)

      out_zip.parent.mkdir(parents=True, exist_ok=True)
      subprocess.run(
          [
              str(self.soong_zip),
              "-o",
              str(out_zip),
              "-P",
              "chroot",
              "-C",
              str(root),
              "-D",
              str(root),
          ],
          check=True,
      )


def main() -> None:
  parser = argparse.ArgumentParser(description=__doc__)
  parser.add_argument("--out", type=Path, required=True, help="Output zip file")
  parser.add_argument(
      "--deapexer", type=Path, required=True, help="Path to deapexer"
  )
  parser.add_argument(
      "--debugfs", type=Path, required=True, help="Path to debugfs"
  )
  parser.add_argument(
      "--fsck-erofs", type=Path, required=True, help="Path to fsck.erofs"
  )
  parser.add_argument(
      "--soong-zip", type=Path, required=True, help="Path to soong_zip"
  )
  parser.add_argument(
      "inputs", type=Path, nargs="+", help="Input APEXes"
  )
  args = parser.parse_args()

  builder = ChrootBuilder(
      deapexer=args.deapexer.absolute(),
      debugfs=args.debugfs.absolute(),
      fsck_erofs=args.fsck_erofs.absolute(),
      soong_zip=args.soong_zip.absolute(),
  )
  builder.build(
      out_zip=args.out.absolute(),
      input_files=[p.absolute() for p in args.inputs],
  )


if __name__ == "__main__":
  main()
