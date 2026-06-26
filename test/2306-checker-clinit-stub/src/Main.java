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

class ClassA {
    public static int field = 1;
}
class ClassB {
    public static int field = 2;
}
class ClassC {
    public static int field = 3;
}

public class Main {
    public static void main(String[] args) {
        $noinline$testClinit();
        $noinline$testMultipleClinit();
        $noinline$testExplicitClinit(true);
    }

    /// CHECK-START-ARM64: void Main.$noinline$testClinit() disassembly (after)
    /// CHECK: LoadClass gen_clinit_check:true
    /// CHECK-NOT: ldrb
    public static void $noinline$testClinit() {
        int x = ClassToInit.staticField;
    }

    /// CHECK-START-ARM64: void Main.$noinline$testMultipleClinit() disassembly (after)
    /// CHECK: LoadClass gen_clinit_check:true
    /// CHECK: LoadClass gen_clinit_check:true
    /// CHECK: LoadClass gen_clinit_check:true

    /// CHECK-START-ARM64: void Main.$noinline$testMultipleClinit() disassembly (after)
    /// CHECK: LoadClass gen_clinit_check:true
    /// CHECK-NOT: ldrb
    public static void $noinline$testMultipleClinit() {
        int a = ClassA.field;
        int b = ClassB.field;
        int c = ClassC.field;
    }

    /// CHECK-START-ARM64: void Main.$noinline$testExplicitClinit(boolean) disassembly (after)
    /// CHECK: LoadClass gen_clinit_check:false
    /// CHECK: ClinitCheck
    /// CHECK-NOT: ldrb
    public static void $noinline$testExplicitClinit(boolean cond) {
        Class<?> clazz = ClassForExplicit.class;
        if (cond) {
            int x = ClassForExplicit.field;
        }
    }
}
