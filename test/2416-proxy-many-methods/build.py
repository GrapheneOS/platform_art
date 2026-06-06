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

import os
from pathlib import Path

def to_base52(n):
  chars = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ"
  if n == 0:
    return "a"
  result = []
  while n > 0:
    result.append(chars[n % 52])
    n //= 52
  return "".join(reversed(result))

def build(ctx):
  # 1. Create src/ directory inside the temporary Soong sandbox
  src_dir = ctx.test_dir / "src"
  src_dir.mkdir(exist_ok=True)

  # 2. Dynamically generate the 30,000-method PlaceholderInterface.java inside the sandbox.
  with open(src_dir / "PlaceholderInterface.java", "w") as f:
    f.write("public interface PlaceholderInterface {\n")
    for i in range(30000):
      # Overload with base-52 case-sensitive names to minimize DEX string table sizes
      f.write(f"  void m{to_base52(i)}();\n")
    f.write("}\n")

  # 3. Execute the standard Soong test build pipeline.
  # This dynamically compiles Main.java, compiles our generated PlaceholderInterface.java,
  # and packages them in a single JAR.
  ctx.default_build()

