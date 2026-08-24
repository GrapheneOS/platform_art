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
import subprocess
import tempfile
from typing import List

APEX_RENAMES = {
    "com.android.art.testing": "com.android.art",
    "art_fake_com.android.os.statsd": "com.android.os.statsd",
}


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

  def build(self, out_zip: Path, input_files: List[Path]) -> None:
    with tempfile.TemporaryDirectory() as temp_dir:
      root = Path(temp_dir)
      apex_dir = root / "apex"
      apex_dir.mkdir(parents=True, exist_ok=True)

      for input_file in input_files:
        if input_file.name.endswith(".apex") or input_file.name.endswith(".capex"):
          self.extract_apex(input_file, apex_dir)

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
