/*
 * Copyright (C) 2026 The Android Open Source Project
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

public class Main {
  public static void main(String[] args) throws Exception {
    try {
      // Load the class containing a massive number of virtual methods.
      // Since the total virtual methods (BigClass + inherited from Object) exceeds 65,535,
      // class linking will fail with a LinkageError due to the vtable limit.
      Class<?> unused = BigClass.class;
      throw new RuntimeException("Failed: Expected vtable capacity LinkageError was not thrown");
    } catch (LinkageError e) {
      // Getting the exception is expected.
    }
  }
}
