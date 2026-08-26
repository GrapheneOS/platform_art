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

"""
This script generates the runner directory containing bash scripts and JSON test
configurations for executing ART run-tests and gtests in CI without testrunner.py.
"""

from argparse import ArgumentParser
import json
from multiprocessing import cpu_count
from os import getcwd
from pathlib import Path
import re
from shutil import rmtree
import subprocess
import sys
import tempfile
from typing import Any, Dict, List, Tuple
from zipfile import ZipFile

from globals import BOOTCLASSPATH
import knownfailures

TRADEFED_VARIANTS = [
    ["--baseline"],
    ["--interpreter"],
    ["--interp-ac"],
    ["--jit", "--debuggable"],
    ["--jit"],
    ["--optimizing", "--debuggable"],
    ["--optimizing"],
    ["--speed-profile"],
]

TRADEFED_CTS_TESTS = {
    "048-reflect-v8",
    "018-stack-overflow",
}

DISABLED_GTEST_TESTS = {
    "art_runtime_tests": (
        "HiddenApiTest.DexDomain_System*:OatFileAssistantBaseTest.SystemFrameworkDir"
    ),
}


# Create bash script that compiles the boot image on device.
# This is currently only used for eng-prod testing (which is different
# to the local and LUCI code paths that use buildbot-sync.sh script).
def create_setup_script(bitness: int, isa: str) -> List[str]:
  assert bitness in {32, 64}
  out = "/data/local/tmp/art/apex/art_boot_images"
  jar = BOOTCLASSPATH
  dex2oat_bin = "dex2oat64" if bitness == 64 else "dex2oat32"
  bcp_str = ":".join(jar)
  cmd = [
    f"/apex/com.android.art/bin/{dex2oat_bin}",
    "--runtime-arg", f"-Xbootclasspath:{bcp_str}",
    "--runtime-arg", f"-Xbootclasspath-locations:{bcp_str}",
  ] + [f"--dex-file={j}" for j in jar] + [f"--dex-location={j}" for j in jar] + [
    f"--instruction-set={isa}",
    "--base=0x70000000",
    "--compiler-filter=speed-profile",
    "--profile-file=/apex/com.android.art/etc/boot-image.prof",
    "--avoid-storing-invocation",
    "--generate-debug-info",
    "--generate-build-id",
    "--image-format=lz4hc",
    "--strip",
    "--android-root=out/empty",
    f"--image={out}/{isa}/boot.art",
    f"--oat-file={out}/{isa}/boot.oat",
  ]
  return [
    "#!/bin/sh",
    "set -e",
    f"rm -rf {out}/{isa}",
    f"mkdir -p {out}/{isa}",
    " ".join(cmd),
    "rm -rf /data/local/tmp/art_boot_images",
    f"ln -sfn {out} /data/local/tmp/art_boot_images",
    f"ln -sfn {isa}/boot.art {out}/boot.art",
    f"ln -sfn {isa}/boot.oat {out}/boot.oat",
  ]


def create_setup_entry(
    out: Path, prefix: str, bitness: int, isa: str, root: bool, tags: List[str]
) -> Tuple[Dict[str, Any], List[str]]:
  DEVICE_DIR = Path("/data/local/tmp/art")
  if root:
    # Very simple wrapper to isolate the test execution.
    # It is not full/proper chroot, and uses simpler solution for now.
    # It runs in 'unshare' to make the mount points independent for this process
    # (which applies only to this process, so there is no unmount needed later).
    wrapper1 = out / f"wrapper1.{isa}.sh"
    wrapper1.write_text("\n".join([
        "#!/bin/sh",
        "set -e",
        f"su root unshare --mount sh {DEVICE_DIR}/wrapper2.{isa}.sh $@",
    ]))

    # Inner wrapper - set up chroot environment and execute command inside unshared namespace.
    wrapper2 = out / f"wrapper2.{isa}.sh"
    wrapper2.write_text("\n".join([
        "#!/bin/sh",
        "set -e",
        "mount -o rprivate none /",
        f'CHROOT_DIR="{DEVICE_DIR}/chroot"',
        'mkdir -p "$CHROOT_DIR/proc"',
        'mount -t proc proc "$CHROOT_DIR/proc"',
        'mkdir -p "$CHROOT_DIR/sys"',
        'mount -t sysfs sysfs "$CHROOT_DIR/sys"',
        'mkdir -p "$CHROOT_DIR/dev"',
        'mount --bind /dev "$CHROOT_DIR/dev"',
        'mkdir -p "$CHROOT_DIR/data/local/tmp"',
        'mount --bind /data/local/tmp "$CHROOT_DIR/data/local/tmp"',
        'mkdir -p "$CHROOT_DIR/system"',
        'mount --bind /system "$CHROOT_DIR/system"',
        'mkdir -p "$CHROOT_DIR/linkerconfig"',
        'mount --bind /linkerconfig "$CHROOT_DIR/linkerconfig"',
        "for a in `ls /apex`; do",
        "  a_base=`echo \"$a\" | sed 's/@.*//'`",
        '  if [ -d "/apex/$a" ] && [ ! -f "$CHROOT_DIR/apex/$a_base/apex_manifest.pb" ]; then',
        '    mkdir -p "$CHROOT_DIR/apex/$a" && mount --bind "/apex/$a" "$CHROOT_DIR/apex/$a"',
        "  fi",
        "done",
        'chroot "$CHROOT_DIR" /system/bin/sh "$@"',
    ]))
    wrap = ["sh", f"{DEVICE_DIR}/{wrapper1.name}"]
  else:
    # All tests need signal_dumper to handle timeouts and backtraces.
    wrapper = out / f"wrapper.{isa}.sh"
    wrapper.write_text("\n".join([
        "#!/bin/sh",
        "set -e",
        f"export PATH=$PATH:{DEVICE_DIR}/chroot/apex/com.android.art/bin",
        "sh $@",
    ]))
    wrap = ["sh", f"{DEVICE_DIR}/{wrapper.name}"]

  setup_name = f"setup.{isa}.sh"
  (out / setup_name).write_text("\n".join(create_setup_script(bitness, isa)))

  setup_entry = {
      "name": f"{prefix}.setup#compile-boot-image",
      "tags": tags,
      "cmds": [
          {"kind": "shell", "args": ["rm", "-rf", f"{DEVICE_DIR}/chroot"]},
          {"kind": "push", "args": ["../chroot", f"{DEVICE_DIR}/chroot"]},
          *([
              {"kind": "push", "args": [f"wrapper1.{isa}.sh", f"{DEVICE_DIR}/wrapper1.{isa}.sh"]},
              {"kind": "push", "args": [f"wrapper2.{isa}.sh", f"{DEVICE_DIR}/wrapper2.{isa}.sh"]},
          ] if root else [
              {"kind": "push", "args": [f"wrapper.{isa}.sh", f"{DEVICE_DIR}/wrapper.{isa}.sh"]},
          ]),
          {"kind": "push", "args": [setup_name, f"{DEVICE_DIR}/{setup_name}"]},
          {"kind": "shell", "args": ["rm", "-rf", f"{DEVICE_DIR}/test"]},
          {"kind": "shell", "args": wrap + [f"{DEVICE_DIR}/{setup_name}"]},
      ],
  }
  return setup_entry, wrap


# Create bash scripts that can fully execute the run tests.
# This can be used in CI to execute the tests without running `testrunner.py`.
# This takes into account any custom behaviour defined in per-test `run.py`.
# We generate distinct scripts for all of the pre-defined variants.
def create_ci_runner_scripts(
    out: Path,
    mode: str,
    test_names: List[str],
    bitness: int,
    isa: str,
    root: bool,
    tags: List[str],
    setup_name: str,
    wrap: List[str],
) -> List[Dict[str, Any]]:
  assert bitness in {32, 64}
  DEVICE_DIR = Path("/data/local/tmp/art")
  out.mkdir(parents=True, exist_ok=True)
  old_files = set(Path(out).glob("*/*.sh"))

  prefix = f"run-test-{isa}" + ("-root" if root else "-no-root")

  skip = knownfailures.TRADEFED
  if not root:
    skip = skip | knownfailures.TRADEFED_NO_ROOT
  test_names = list(set(test_names) - skip)
  if not test_names:
    return []

  python = sys.executable
  script = 'art/test/testrunner/testrunner.py'
  envs = {
    "ANDROID_BUILD_TOP": str(Path(getcwd()).absolute()),
    "ART_TEST_RUN_FROM_SOONG": "true",
    "TARGET_ARCH": isa,
    "TMPDIR": str(Path(getcwd()) / "tmp"),
  }
  Path(envs["TMPDIR"]).mkdir(parents=True, exist_ok=True)
  variants = TRADEFED_VARIANTS
  # TODO(b/530799320): Re-enable speed profile variant on no-root.
  # It is disabled for now, because profman requires root/selinux.
  if not root:
    variants = [v for v in variants if "--speed-profile" not in v]
  for variant in variants:
    args = [
      f"--run-test-option=--create-runner={out}",
      f"-j={cpu_count()}",
      f"--{mode}",
      f"--{bitness}",
    ] + variant
    if root:
      args += ["--debug"]
    else:
      args += ["--ndebug"]
    subprocess.run([python, script] + args + test_names, env=envs, check=True)

  tests: List[Dict[str, Any]] = []
  for runner in sorted(set(Path(out).glob("*/*.sh")) - old_files):
    test_name = runner.parent.name
    m = re.search("FULL_TEST_NAME=(.*)", runner.read_text())
    assert m, f"Can not find full test name of {test_name}"
    full_name = f"{prefix}.{test_name}#{m.group(1).replace(test_name, '')}"
    extra_tags: List[str] = []
    if test_name in TRADEFED_CTS_TESTS:
      extra_tags += ["cts", "mcts"]

    test_hash = runner.stem
    target_dir = f"{DEVICE_DIR}/test/{test_hash}"
    tests.append({
      "name": full_name,
      "tags": tags + extra_tags,
      "deps": [setup_name],
      "cmds": [
        {"kind": "push", "args": [f"../{mode}/{test_name}", f"{target_dir}"]},
        {"kind": "push", "args": [str(runner.relative_to(out)), f"{target_dir}/run.sh"]},
        {"kind": "shell", "args": wrap + [f"{target_dir}/run.sh"]},
      ],
    })
  return tests


# Create bash scripts that can execute gtests on device inside chroot.
def create_ci_gtest_runner_scripts(
    out: Path,
    test_names: List[str],
    isa: str,
    root: bool,
    tags: List[str],
    setup_name: str,
    wrap: List[str],
) -> List[Dict[str, Any]]:
  if not test_names:
    return []

  DEVICE_DIR = Path("/data/local/tmp/art")
  out.mkdir(parents=True, exist_ok=True)
  prefix = f"gtest-{isa}" + ("-root" if root else "-no-root")
  tests: List[Dict[str, Any]] = []

  for test_name in sorted(test_names):
    test_dir = out / test_name
    test_dir.mkdir(parents=True, exist_ok=True)

    disabled = DISABLED_GTEST_TESTS.get(test_name, "")
    gtest_filter_arg = f' --gtest_filter="-{disabled}"' if disabled else ""

    runner_script = test_dir / f"run_{isa}.sh"
    runner_script.write_text("\n".join([
        "#!/bin/sh",
        "set -e",
        "export ANDROID_ART_ROOT=/apex/com.android.art",
        "export ANDROID_I18N_ROOT=/apex/com.android.i18n",
        "export ANDROID_TZDATA_ROOT=/apex/com.android.tzdata",
        f'/apex/com.android.art/bin/art/{isa}/{test_name}{gtest_filter_arg} "$@"',
    ]))

    full_name = f"{prefix}.{test_name}#{test_name}"
    target_dir = f"{DEVICE_DIR}/test/{test_name}_{isa}"
    tests.append({
        "name": full_name,
        "tags": tags,
        "deps": [setup_name],
        "cmds": [
            {"kind": "push", "args": [str(runner_script.relative_to(out)), f"{target_dir}/run.sh"]},
            {"kind": "shell", "args": wrap + [f"{target_dir}/run.sh"]},
        ],
    })

  return tests


def main() -> None:
  parser = ArgumentParser(description=__doc__)
  parser.add_argument("--out", type=Path, required=True, help="Output zip file")
  parser.add_argument("--soong_zip", type=Path, required=True, help="Path to soong_zip")
  parser.add_argument("--test-dir-regex", help="Regex to filter test directories")
  parser.add_argument("srcs", nargs="*", type=Path, help="Test source files and shard zips")
  args = parser.parse_args()

  android_build_top = Path(getcwd()).absolute()
  test_dir_regex = re.compile(args.test_dir_regex) if args.test_dir_regex else re.compile(".*")

  # Extract shard zip files if provided in srcs.
  out_zip_dir = android_build_top / "out" / "zip"
  zip_files = [s for s in args.srcs if s.suffix == ".zip"]
  for zf_path in zip_files:
    with ZipFile(zf_path, "r") as zf:
      zf.extractall(out_zip_dir)

  target_dir = out_zip_dir / "target"
  if target_dir.exists():
    test_names = sorted([
        d.name for d in target_dir.iterdir()
        if d.is_dir() and d.name[0].isdigit() and test_dir_regex.search(str(d))
    ])
  else:
    test_dir = android_build_top / "art" / "test"
    test_names = sorted([
        d.name for d in test_dir.iterdir()
        if d.is_dir() and d.name[0].isdigit() and test_dir_regex.search(str(d))
    ])

  with tempfile.TemporaryDirectory() as temp_dir:
    ziproot = Path(temp_dir)
    out = ziproot / "runner"
    out.mkdir(parents=True, exist_ok=True)
    dst = out / args.out.with_suffix(".tests.json").name

    tests_runner: List[Dict[str, Any]] = []
    chroot_art_bin = out_zip_dir / "chroot" / "apex" / "com.android.art" / "bin" / "art"
    for bitness, isa, adb_tags in [
        (32, "arm", ["armeabi-v7a"]),
        (64, "arm64", ["arm64-v8a"]),
        (32, "x86", ["x86"]),
        (64, "x86_64", ["x86_64"]),
    ]:
      isa_bin_dir = chroot_art_bin / isa
      gtest_names = sorted([
          f.name for f in isa_bin_dir.iterdir()
          if f.is_file() and f.name.startswith("art_") and f.name.endswith("_tests")
      ]) if isa_bin_dir.exists() else []

      for root, root_tags in [
          (True, ["root"]),
          (False, ["no-root"]),
      ]:
        tags = adb_tags + root_tags
        prefix = f"run-test-{isa}" + ("-root" if root else "-no-root")
        setup, wrap = create_setup_entry(out, prefix, bitness, isa, root, tags)
        tests_runner.append(setup)
        tests_runner += create_ci_runner_scripts(
            out,
            "target",
            test_names,
            bitness,
            isa,
            root,
            tags + ["runtest"],
            setup["name"],
            wrap,
        )
        tests_runner += create_ci_gtest_runner_scripts(
            out,
            gtest_names,
            isa,
            root,
            tags + ["gtest"],
            setup["name"],
            wrap,
        )

    dst.write_text(json.dumps(tests_runner, indent=2))

    out_path = android_build_top / args.out if not args.out.is_absolute() else args.out
    out_path.parent.mkdir(parents=True, exist_ok=True)
    soong_zip = (
        android_build_top / args.soong_zip
        if not args.soong_zip.is_absolute()
        else args.soong_zip
    )
    subprocess.run([
        str(soong_zip),
        "-L", "0",
        "-o", str(out_path),
        "-C", str(ziproot),
        "-D", str(out),
    ], check=True)

  rmtree(out_zip_dir, ignore_errors=True)


if __name__ == "__main__":
  main()
