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
    // 1. Verify invoke-super on its own final method without a corresponding
    // method in its superclass throws NoSuchMethodError.
    try {
      Class<?> c = Class.forName("InvalidClass");
      Object obj = c.getDeclaredConstructor().newInstance();
      c.getMethod("testSuperSameClass").invoke(obj);
      throw new Error(
          "Expected same-class invoke-super to throw NoSuchMethodError, but it completed "
          + "normally.");
    } catch (Throwable t) {
      Throwable cause = t;
      if (t instanceof java.lang.reflect.InvocationTargetException) {
        cause = t.getCause();
      }
      if (!(cause instanceof NoSuchMethodError)) {
        throw new Error(
            "Expected same-class invoke-super to throw NoSuchMethodError, but got: " + cause,
            cause);
      }
    }

    // 2. Verify superclass invoke-super on final method executes successfully.
    try {
      Derived d = new Derived();
      d.testSuperOk();
    } catch (Throwable t) {
      throw new Error("Expected superclass invoke-super to succeed, but got: " + t, t);
    }
  }
}
