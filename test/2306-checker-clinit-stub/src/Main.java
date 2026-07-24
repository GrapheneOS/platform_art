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

class ClassToInit {
    public static int staticField = 42;
}

class ClassForExplicit {
    public static int field = 99;
}

public class Main {
    public static void main(String[] args) {
        $noinline$testClinit();
        $noinline$testExplicitClinit(true);
    }

    // In this case the clinit check is folded into the LoadClass so we don't call the stub.

    /// CHECK-START-ARM64: void Main.$noinline$testClinit() disassembly (after)
    /// CHECK: LoadClass gen_clinit_check:true
    /// CHECK: ldrb
    /// CHECK-NOT: adr
    public static void $noinline$testClinit() {
        int x = ClassToInit.staticField;
    }

    /// CHECK-START-ARM64: void Main.$noinline$testExplicitClinit(boolean) disassembly (after)
    /// CHECK: LoadClass gen_clinit_check:false
    /// CHECK: ClinitCheck
    /// CHECK: adr

    // We can remove the slow path from the explicit clinit check

    /// CHECK-START-ARM64: void Main.$noinline$testExplicitClinit(boolean) disassembly (after)
    /// CHECK: LoadClassSlowPathARM64
    /// CHECK-NOT: LoadClassSlowPathARM64
    public static void $noinline$testExplicitClinit(boolean cond) {
        Class<?> clazz = ClassForExplicit.class;
        if (cond) {
            int x = ClassForExplicit.field;
        }
    }
}
