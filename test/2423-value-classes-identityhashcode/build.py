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


def build(ctx):
  # TODO(b/488315413): set source/target to 25 once Java 25 is fully rolled out to enable flexible
  # constructors.
  # d8_flags is to to enable record classes support.
  ctx.default_build(javac_source_arg="17",
                    javac_target_arg="17",
                    d8_flags=["-JDcom.android.tools.r8.emitRecordAnnotationsInDex"])
