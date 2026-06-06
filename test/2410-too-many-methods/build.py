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
  # 1. Create src/ directory inside the temporary Soong sandbox (should already exist, but be safe)
  src_dir = ctx.test_dir / "src"
  src_dir.mkdir(exist_ok=True)

  # Number of methods per class file to keep within constant pool / method limits (65,535)
  methods_per_class = 10000
  total_methods = 65532

  num_classes = (total_methods + methods_per_class - 1) // methods_per_class

  # 2. Dynamically generate the superclass chain of Java files.
  for c in range(num_classes):
    class_name = f"BaseClass{c+1}" if c < num_classes - 1 else "BigClass"
    super_name = f"BaseClass{c}" if c > 0 else "java.lang.Object"

    start_method = c * methods_per_class
    end_method = min((c + 1) * methods_per_class, total_methods)

    with open(src_dir / f"{class_name}.java", "w") as f:
      f.write(f"public abstract class {class_name} extends {super_name} {{\n")
      for i in range(start_method, end_method):
        f.write(f"  public abstract void m_{to_base52(i)}();\n")
      f.write("}\n")

  # 3. Execute the standard Soong test build pipeline.
  # This dynamically compiles Main.java and our generated classes in src/.
  ctx.default_build()

