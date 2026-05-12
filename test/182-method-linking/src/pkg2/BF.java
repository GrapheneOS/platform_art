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

package pkg2;

import pkg1.A;

// This class is used only for compilation. At runtime, the version from src2/ is loaded.
public class BF extends A {
    /*package-private*/ /* final */ void foo() {
        System.out.println("pkg2.BF.foo (final)");
    }

    public void callBFFoo() {
        foo();
    }
}
