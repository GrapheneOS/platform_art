#  Copyright (C) 2026 The Android Open Source Project
#
#  Licensed under the Apache License, Version 2.0 (the "License");
#  you may not use this file except in compliance with the License.
#  You may obtain a copy of the License at
#
#       http://www.apache.org/licenses/LICENSE-2.0
#
#  Unless required by applicable law or agreed to in writing, software
#  distributed under the License is distributed on an "AS IS" BASIS,
#  WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
#  See the License for the specific language governing permissions and
#  limitations under the License.

def run(ctx, args):
  # Disable JIT compilation even if the testrunner requested it.
  # We want to force JIT to be created (via -Xjitsaveprofilinginfo) but JIT
  # compilation to be disabled.
  args.jit = False
  # Force compiler filter to verify to prevent AOT compilation in all configurations.
  args.Xcompiler_option.append("--compiler-filter=verify")
  ctx.default_run(args, runtime_option=["-Xusejit:false", "-Xjitsaveprofilinginfo"])

  # Strip the expected error message when JIT compilation is disabled.
  ctx.run(fr"sed -i '/JIT compilation is disabled. Thus, cannot attach dynamic instrumentation./d' '{args.stderr_file}'")

