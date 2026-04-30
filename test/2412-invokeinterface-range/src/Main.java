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

import java.lang.reflect.Method;

public class Main {
  public static void main(String[] args) throws Exception {
    Class<?> testClass = Class.forName("TestClass");
    Object testObj = testClass.newInstance();
    Class<?> testRunner = Class.forName("TestRunner");
    Class<?> myInterface = Class.forName("MyInterface");

    // Case 1: invoke-interface/range on final Object method (getClass)
    Method m1 = testRunner.getDeclaredMethod("runGetClassRange", myInterface);
    Object res1 = m1.invoke(null, testObj);
    if (res1 != testClass) {
        throw new Error("Assertion failed for getClass");
    }

    // Case 2: invoke-interface/range on non-final Object method (toString)
    Method m2 = testRunner.getDeclaredMethod("runToStringRange", myInterface);
    Object res2 = m2.invoke(null, testObj);
    if (res2 == null) {
        throw new Error("Assertion failed for toString");
    }
  }
}
