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
  public static void main(String[] args) {
    Base obj = new Derived();
    String res = obj.finalMethod();
    if (!res.equals("Final method")) {
        throw new Error("Assertion failed: " + res);
    }

    String res2 = obj.nonFinalMethod();
    if (!res2.equals("Non-final method from Derived")) {
        throw new Error("Assertion failed: " + res2);
    }
  }
}

class Base {
  public final String finalMethod() {
    return "Final method";
  }

  public String nonFinalMethod() {
    return "Non-final method";
  }
}

class Derived extends Base {
  @Override
  public String nonFinalMethod() {
    return "Non-final method from Derived";
  }
}
