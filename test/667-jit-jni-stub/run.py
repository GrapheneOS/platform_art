#!/bin/bash
#
# Copyright (C) 2017 The Android Open Source Project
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


def run(ctx, args):
  # This test expects `callThrough()` to start without prebuilt AOT code, then have its JNI stub
  # compiled by the JIT and later explicitly collected.
  #   - prebuild=False avoids starting with AOT-compiled code.
  #   - Xjitinitialsize:32M increases the size of the JIT code-cache to prevent an unexpected
  #     code-cache collection from the GC so the test only sees collections that it explicitly
  #     triggers.
  #   - compiler-filter=speed enables JNI compilation unlike the default verify/assume-verified
  #     filters which can be seen in CompilerFilter::IsJniCompilationEnabled.
  ctx.default_run(
      args,
      prebuild=False,
      runtime_option=["-Xjitinitialsize:32M"],
      Xcompiler_option=["--compiler-filter=speed"],
      test_args=["enabled"])

  # Negative case: Use the verify filter to disable JNI compilation, so that the native method uses
  # the GenericJniTrampoline instead.
  ctx.default_run(
      args,
      prebuild=False,
      runtime_option=["-Xjitinitialsize:32M"],
      Xcompiler_option=["--compiler-filter=verify"],
      test_args=["disabled"])
