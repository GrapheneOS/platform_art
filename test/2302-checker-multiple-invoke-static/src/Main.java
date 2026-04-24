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

class Other {
    public static void $noinline$foo() {
        System.out.println("Foo called");
    }
}

public class Main {
    public static void main(String[] args) {
        $noinline$testSingleInvoke();
        $noinline$testTwoInvokes();
        $noinline$testTenInvokes();
        $noinline$testSingleRelroInvoke();
        $noinline$testTwoRelroInvokes();
        $noinline$testTenRelroInvokes();
    }

    /// CHECK-START: void Main.$noinline$testSingleInvoke() prepare_for_register_allocation (after)
    /// CHECK: InvokeStaticOrDirect shared_slow_path:false

    /// CHECK-START-ARM64: void Main.$noinline$testSingleInvoke() disassembly (after)
    /// CHECK-NOT: SharedInvokeBssStaticOrDirectSlowPathARM64

    /// CHECK-START-ARM: void Main.$noinline$testSingleInvoke() disassembly (after)
    /// CHECK-NOT: SharedInvokeBssStaticOrDirectSlowPathARMVIXL

    /// CHECK-START-X86: void Main.$noinline$testSingleInvoke() disassembly (after)
    /// CHECK-NOT: SharedInvokeBssStaticOrDirectSlowPathX86

    /// CHECK-START-X86_64: void Main.$noinline$testSingleInvoke() disassembly (after)
    /// CHECK-NOT: SharedInvokeBssStaticOrDirectSlowPathX86_64

    /// CHECK-START-RISCV64: void Main.$noinline$testSingleInvoke() disassembly (after)
    /// CHECK-NOT: SharedInvokeBssStaticOrDirectSlowPathRISCV64
    public static void $noinline$testSingleInvoke() {
        Other.$noinline$foo();
    }

    /// CHECK-START: void Main.$noinline$testTwoInvokes() prepare_for_register_allocation (after)
    /// CHECK: InvokeStaticOrDirect shared_slow_path:true
    /// CHECK: InvokeStaticOrDirect shared_slow_path:true

    /// CHECK-START-ARM64: void Main.$noinline$testTwoInvokes() disassembly (after)
    /// CHECK: SharedInvokeBssStaticOrDirectSlowPathARM64
    /// CHECK-NOT: SharedInvokeBssStaticOrDirectSlowPathARM64

    /// CHECK-START-ARM: void Main.$noinline$testTwoInvokes() disassembly (after)
    /// CHECK: SharedInvokeBssStaticOrDirectSlowPathARMVIXL
    /// CHECK-NOT: SharedInvokeBssStaticOrDirectSlowPathARMVIXL

    /// CHECK-START-X86: void Main.$noinline$testTwoInvokes() disassembly (after)
    /// CHECK-NOT: SharedInvokeBssStaticOrDirectSlowPathX86

    /// CHECK-START-X86_64: void Main.$noinline$testTwoInvokes() disassembly (after)
    /// CHECK: SharedInvokeBssStaticOrDirectSlowPathX86_64
    /// CHECK-NOT: SharedInvokeBssStaticOrDirectSlowPathX86_64

    /// CHECK-START-RISCV64: void Main.$noinline$testTwoInvokes() disassembly (after)
    /// CHECK: SharedInvokeBssStaticOrDirectSlowPathRISCV64
    /// CHECK-NOT: SharedInvokeBssStaticOrDirectSlowPathRISCV64
    public static void $noinline$testTwoInvokes() {
        Other.$noinline$foo();
        Other.$noinline$foo();
    }

    /// CHECK-START: void Main.$noinline$testTenInvokes() prepare_for_register_allocation (after)
    /// CHECK: InvokeStaticOrDirect shared_slow_path:true
    /// CHECK: InvokeStaticOrDirect shared_slow_path:true
    /// CHECK: InvokeStaticOrDirect shared_slow_path:true
    /// CHECK: InvokeStaticOrDirect shared_slow_path:true
    /// CHECK: InvokeStaticOrDirect shared_slow_path:true
    /// CHECK: InvokeStaticOrDirect shared_slow_path:true
    /// CHECK: InvokeStaticOrDirect shared_slow_path:true
    /// CHECK: InvokeStaticOrDirect shared_slow_path:true
    /// CHECK: InvokeStaticOrDirect shared_slow_path:true
    /// CHECK: InvokeStaticOrDirect shared_slow_path:true

    /// CHECK-START-ARM64: void Main.$noinline$testTenInvokes() disassembly (after)
    /// CHECK: SharedInvokeBssStaticOrDirectSlowPathARM64
    /// CHECK-NOT: SharedInvokeBssStaticOrDirectSlowPathARM64

    /// CHECK-START-ARM: void Main.$noinline$testTenInvokes() disassembly (after)
    /// CHECK: SharedInvokeBssStaticOrDirectSlowPathARMVIXL
    /// CHECK-NOT: SharedInvokeBssStaticOrDirectSlowPathARMVIXL

    /// CHECK-START-X86: void Main.$noinline$testTenInvokes() disassembly (after)
    /// CHECK-NOT: SharedInvokeBssStaticOrDirectSlowPathX86

    /// CHECK-START-X86_64: void Main.$noinline$testTenInvokes() disassembly (after)
    /// CHECK: SharedInvokeBssStaticOrDirectSlowPathX86_64
    /// CHECK-NOT: SharedInvokeBssStaticOrDirectSlowPathX86_64

    /// CHECK-START-RISCV64: void Main.$noinline$testTenInvokes() disassembly (after)
    /// CHECK: SharedInvokeBssStaticOrDirectSlowPathRISCV64
    /// CHECK-NOT: SharedInvokeBssStaticOrDirectSlowPathRISCV64
    public static void $noinline$testTenInvokes() {
        Other.$noinline$foo();
        Other.$noinline$foo();
        Other.$noinline$foo();
        Other.$noinline$foo();
        Other.$noinline$foo();
        Other.$noinline$foo();
        Other.$noinline$foo();
        Other.$noinline$foo();
        Other.$noinline$foo();
        Other.$noinline$foo();
    }

    /// CHECK-START: void Main.$noinline$testSingleRelroInvoke() prepare_for_register_allocation (after)
    /// CHECK: InvokeStaticOrDirect method_name:java.lang.Integer.toString method_load_kind:BootImageRelRo shared_slow_path:false

    /// CHECK-START-ARM64: void Main.$noinline$testSingleRelroInvoke() disassembly (after)
    /// CHECK-NOT: SharedInvokeBssStaticOrDirectSlowPathARM64

    /// CHECK-START-ARM: void Main.$noinline$testSingleRelroInvoke() disassembly (after)
    /// CHECK-NOT: SharedInvokeBssStaticOrDirectSlowPathARMVIXL

    /// CHECK-START-X86: void Main.$noinline$testSingleRelroInvoke() disassembly (after)
    /// CHECK-NOT: SharedInvokeBssStaticOrDirectSlowPathX86

    /// CHECK-START-X86_64: void Main.$noinline$testSingleRelroInvoke() disassembly (after)
    /// CHECK-NOT: SharedInvokeBssStaticOrDirectSlowPathX86_64

    /// CHECK-START-RISCV64: void Main.$noinline$testSingleRelroInvoke() disassembly (after)
    /// CHECK-NOT: SharedInvokeBssStaticOrDirectSlowPathRISCV64
    public static void $noinline$testSingleRelroInvoke() {
        $noinline$assertStringEquals("1", Integer.toString(1, 16));
    }

    /// CHECK-START: void Main.$noinline$testTwoRelroInvokes() prepare_for_register_allocation (after)
    /// CHECK: InvokeStaticOrDirect method_name:java.lang.Integer.toString method_load_kind:BootImageRelRo shared_slow_path:true
    /// CHECK: InvokeStaticOrDirect method_name:java.lang.Integer.toString method_load_kind:BootImageRelRo shared_slow_path:true

    // One for Integer.toString and one for assertStringEquals

    /// CHECK-START-ARM64: void Main.$noinline$testTwoRelroInvokes() disassembly (after)
    /// CHECK: SharedInvokeBssStaticOrDirectSlowPathARM64
    /// CHECK: SharedInvokeBssStaticOrDirectSlowPathARM64
    /// CHECK-NOT: SharedInvokeBssStaticOrDirectSlowPathARM64

    /// CHECK-START-ARM: void Main.$noinline$testTwoRelroInvokes() disassembly (after)
    /// CHECK: SharedInvokeBssStaticOrDirectSlowPathARMVIXL
    /// CHECK: SharedInvokeBssStaticOrDirectSlowPathARMVIXL
    /// CHECK-NOT: SharedInvokeBssStaticOrDirectSlowPathARMVIXL

    /// CHECK-START-X86: void Main.$noinline$testTwoRelroInvokes() disassembly (after)
    /// CHECK-NOT: SharedInvokeBssStaticOrDirectSlowPathX86

    /// CHECK-START-X86_64: void Main.$noinline$testTwoRelroInvokes() disassembly (after)
    /// CHECK: SharedInvokeBssStaticOrDirectSlowPathX86_64
    /// CHECK: SharedInvokeBssStaticOrDirectSlowPathX86_64
    /// CHECK-NOT: SharedInvokeBssStaticOrDirectSlowPathX86_64

    /// CHECK-START-RISCV64: void Main.$noinline$testTwoRelroInvokes() disassembly (after)
    /// CHECK: SharedInvokeBssStaticOrDirectSlowPathRISCV64
    /// CHECK: SharedInvokeBssStaticOrDirectSlowPathRISCV64
    /// CHECK-NOT: SharedInvokeBssStaticOrDirectSlowPathRISCV64
    public static void $noinline$testTwoRelroInvokes() {
        $noinline$assertStringEquals("1", Integer.toString(1, 16));
        $noinline$assertStringEquals("2", Integer.toString(2, 16));
    }

    /// CHECK-START: void Main.$noinline$testTenRelroInvokes() prepare_for_register_allocation (after)
    /// CHECK: InvokeStaticOrDirect method_name:java.lang.Integer.toString method_load_kind:BootImageRelRo shared_slow_path:true
    /// CHECK: InvokeStaticOrDirect method_name:java.lang.Integer.toString method_load_kind:BootImageRelRo shared_slow_path:true
    /// CHECK: InvokeStaticOrDirect method_name:java.lang.Integer.toString method_load_kind:BootImageRelRo shared_slow_path:true
    /// CHECK: InvokeStaticOrDirect method_name:java.lang.Integer.toString method_load_kind:BootImageRelRo shared_slow_path:true
    /// CHECK: InvokeStaticOrDirect method_name:java.lang.Integer.toString method_load_kind:BootImageRelRo shared_slow_path:true
    /// CHECK: InvokeStaticOrDirect method_name:java.lang.Integer.toString method_load_kind:BootImageRelRo shared_slow_path:true
    /// CHECK: InvokeStaticOrDirect method_name:java.lang.Integer.toString method_load_kind:BootImageRelRo shared_slow_path:true
    /// CHECK: InvokeStaticOrDirect method_name:java.lang.Integer.toString method_load_kind:BootImageRelRo shared_slow_path:true
    /// CHECK: InvokeStaticOrDirect method_name:java.lang.Integer.toString method_load_kind:BootImageRelRo shared_slow_path:true
    /// CHECK: InvokeStaticOrDirect method_name:java.lang.Integer.toString method_load_kind:BootImageRelRo shared_slow_path:true

    // One for Integer.toString and one for assertStringEquals

    /// CHECK-START-ARM64: void Main.$noinline$testTenRelroInvokes() disassembly (after)
    /// CHECK: SharedInvokeBssStaticOrDirectSlowPathARM64
    /// CHECK: SharedInvokeBssStaticOrDirectSlowPathARM64
    /// CHECK-NOT: SharedInvokeBssStaticOrDirectSlowPathARM64

    /// CHECK-START-ARM: void Main.$noinline$testTenRelroInvokes() disassembly (after)
    /// CHECK: SharedInvokeBssStaticOrDirectSlowPathARMVIXL
    /// CHECK: SharedInvokeBssStaticOrDirectSlowPathARMVIXL
    /// CHECK-NOT: SharedInvokeBssStaticOrDirectSlowPathARMVIXL

    /// CHECK-START-X86: void Main.$noinline$testTenRelroInvokes() disassembly (after)
    /// CHECK-NOT: SharedInvokeBssStaticOrDirectSlowPathX86

    /// CHECK-START-X86_64: void Main.$noinline$testTenRelroInvokes() disassembly (after)
    /// CHECK: SharedInvokeBssStaticOrDirectSlowPathX86_64
    /// CHECK: SharedInvokeBssStaticOrDirectSlowPathX86_64
    /// CHECK-NOT: SharedInvokeBssStaticOrDirectSlowPathX86_64

    /// CHECK-START-RISCV64: void Main.$noinline$testTenRelroInvokes() disassembly (after)
    /// CHECK: SharedInvokeBssStaticOrDirectSlowPathRISCV64
    /// CHECK: SharedInvokeBssStaticOrDirectSlowPathRISCV64
    /// CHECK-NOT: SharedInvokeBssStaticOrDirectSlowPathRISCV64
    public static void $noinline$testTenRelroInvokes() {
        $noinline$assertStringEquals("1", Integer.toString(1, 16));
        $noinline$assertStringEquals("2", Integer.toString(2, 16));
        $noinline$assertStringEquals("3", Integer.toString(3, 16));
        $noinline$assertStringEquals("4", Integer.toString(4, 16));
        $noinline$assertStringEquals("5", Integer.toString(5, 16));
        $noinline$assertStringEquals("6", Integer.toString(6, 16));
        $noinline$assertStringEquals("7", Integer.toString(7, 16));
        $noinline$assertStringEquals("8", Integer.toString(8, 16));
        $noinline$assertStringEquals("9", Integer.toString(9, 16));
        $noinline$assertStringEquals("a", Integer.toString(10, 16));
    }

    public static void $noinline$assertStringEquals(String expected, String actual) {
        if (!expected.equals(actual)) {
            throw new RuntimeException("Strings do not match: " + expected + " != " + actual);
        }
    }
}
