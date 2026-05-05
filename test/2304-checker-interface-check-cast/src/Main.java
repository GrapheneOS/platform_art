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

interface I1 {}
interface I2 {}
class ClassOneInterface implements I1 {}
class ClassTwoInterfaces implements I1, I2 {}

public class Main {
    public static void main(String[] args) {
        ClassOneInterface classOne = new ClassOneInterface();
        ClassTwoInterfaces classTwo = new ClassTwoInterfaces();

        try {
            // Should fail on second cast
            $noinline$testTwoInterfaceCheckCasts(classOne);
            throw new RuntimeException("Expected ClassCastException");
        } catch (ClassCastException e) {
            // Expected
        }
        $noinline$testTwoInterfaceCheckCasts(classTwo);

        $noinline$testSingleInterfaceCheckCast(classOne);
        $noinline$testSingleInterfaceCheckCast(classTwo);
    }

    /// CHECK-START-ARM64: void Main.$noinline$testTwoInterfaceCheckCasts(java.lang.Object) disassembly (after)
    /// CHECK: CheckCast check_kind:interface_check
    /// CHECK-NEXT: cbz
    /// CHECK-NEXT: bl #+0x0
    /// CHECK: CheckCast check_kind:interface_check
    /// CHECK-NEXT: cbz
    /// CHECK-NEXT: bl #+0x0

    /// CHECK-START-ARM64: void Main.$noinline$testTwoInterfaceCheckCasts(java.lang.Object) disassembly (after)
    /// CHECK-NOT: TypeCheckSlowPathARM64
    public static void $noinline$testTwoInterfaceCheckCasts(Object obj) {
        I1 i1 = (I1) obj;
        I2 i2 = (I2) obj;
    }

    // Note that this is shared, even when there's only one check cast in this method

    /// CHECK-START-ARM64: void Main.$noinline$testSingleInterfaceCheckCast(java.lang.Object) disassembly (after)
    /// CHECK: CheckCast check_kind:interface_check
    /// CHECK-NEXT: cbz
    /// CHECK-NEXT: bl #+0x0

    /// CHECK-START-ARM64: void Main.$noinline$testSingleInterfaceCheckCast(java.lang.Object) disassembly (after)
    /// CHECK-NOT: TypeCheckSlowPathARM64
    public static void $noinline$testSingleInterfaceCheckCast(Object obj) {
        I1 i1 = (I1) obj;
    }
}
