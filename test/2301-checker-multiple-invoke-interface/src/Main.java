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

interface MyInterface {
    void $noinline$foo();
}

final class MyClass implements MyInterface {
    public void $noinline$foo() {
        System.out.println("Foo called");
    }
}

public class Main {
    public static void main(String[] args) {
        MyClass obj = new MyClass();
        $noinline$testSingleInvoke(obj);
        $noinline$testTwoInvokes(obj);
        $noinline$testTenInvokes(obj);
    }

    /// CHECK-START: void Main.$noinline$testSingleInvoke(MyInterface) prepare_for_register_allocation (after)
    /// CHECK: InvokeInterface shared_slow_path:false

    /// CHECK-START-X86: void Main.$noinline$testSingleInvoke(MyInterface) disassembly (after)
    /// CHECK-NOT: SharedInvokeInterfaceSlowPathX86

    /// CHECK-START-X86_64: void Main.$noinline$testSingleInvoke(MyInterface) disassembly (after)
    /// CHECK-NOT: SharedInvokeInterfaceSlowPathX86_64

    /// CHECK-START-ARM: void Main.$noinline$testSingleInvoke(MyInterface) disassembly (after)
    /// CHECK-NOT: SharedInvokeInterfaceSlowPathARMVIXL

    /// CHECK-START-ARM64: void Main.$noinline$testSingleInvoke(MyInterface) disassembly (after)
    /// CHECK-NOT: SharedInvokeInterfaceSlowPathARM64

    /// CHECK-START-RISCV64: void Main.$noinline$testSingleInvoke(MyInterface) disassembly (after)
    /// CHECK-NOT: SharedInvokeInterfaceSlowPathRISCV64
    public static void $noinline$testSingleInvoke(MyInterface obj) {
        obj.$noinline$foo();
    }

    /// CHECK-START: void Main.$noinline$testTwoInvokes(MyInterface) prepare_for_register_allocation (after)
    /// CHECK: InvokeInterface shared_slow_path:true
    /// CHECK: InvokeInterface shared_slow_path:true

    // Only one slow path

    /// CHECK-START-X86: void Main.$noinline$testTwoInvokes(MyInterface) disassembly (after)
    /// CHECK: SharedInvokeInterfaceSlowPathX86
    /// CHECK-NOT: SharedInvokeInterfaceSlowPathX86

    /// CHECK-START-X86_64: void Main.$noinline$testTwoInvokes(MyInterface) disassembly (after)
    /// CHECK: SharedInvokeInterfaceSlowPathX86_64
    /// CHECK-NOT: SharedInvokeInterfaceSlowPathX86_64

    /// CHECK-START-ARM: void Main.$noinline$testTwoInvokes(MyInterface) disassembly (after)
    /// CHECK: SharedInvokeInterfaceSlowPathARMVIXL
    /// CHECK-NOT: SharedInvokeInterfaceSlowPathARMVIXL

    /// CHECK-START-ARM64: void Main.$noinline$testTwoInvokes(MyInterface) disassembly (after)
    /// CHECK: SharedInvokeInterfaceSlowPathARM64
    /// CHECK-NOT: SharedInvokeInterfaceSlowPathARM64

    /// CHECK-START-RISCV64: void Main.$noinline$testTwoInvokes(MyInterface) disassembly (after)
    /// CHECK: SharedInvokeInterfaceSlowPathRISCV64
    /// CHECK-NOT: SharedInvokeInterfaceSlowPathRISCV64
    public static void $noinline$testTwoInvokes(MyInterface obj) {
        obj.$noinline$foo();
        obj.$noinline$foo();
    }

    /// CHECK-START: void Main.$noinline$testTenInvokes(MyInterface) prepare_for_register_allocation (after)
    /// CHECK: InvokeInterface shared_slow_path:true
    /// CHECK: InvokeInterface shared_slow_path:true
    /// CHECK: InvokeInterface shared_slow_path:true
    /// CHECK: InvokeInterface shared_slow_path:true
    /// CHECK: InvokeInterface shared_slow_path:true
    /// CHECK: InvokeInterface shared_slow_path:true
    /// CHECK: InvokeInterface shared_slow_path:true
    /// CHECK: InvokeInterface shared_slow_path:true
    /// CHECK: InvokeInterface shared_slow_path:true
    /// CHECK: InvokeInterface shared_slow_path:true

    // Only one slow path

    /// CHECK-START-X86: void Main.$noinline$testTenInvokes(MyInterface) disassembly (after)
    /// CHECK: SharedInvokeInterfaceSlowPathX86
    /// CHECK-NOT: SharedInvokeInterfaceSlowPathX86

    /// CHECK-START-X86_64: void Main.$noinline$testTenInvokes(MyInterface) disassembly (after)
    /// CHECK: SharedInvokeInterfaceSlowPathX86_64
    /// CHECK-NOT: SharedInvokeInterfaceSlowPathX86_64

    /// CHECK-START-ARM: void Main.$noinline$testTenInvokes(MyInterface) disassembly (after)
    /// CHECK: SharedInvokeInterfaceSlowPathARMVIXL
    /// CHECK-NOT: SharedInvokeInterfaceSlowPathARMVIXL

    /// CHECK-START-ARM64: void Main.$noinline$testTenInvokes(MyInterface) disassembly (after)
    /// CHECK: SharedInvokeInterfaceSlowPathARM64
    /// CHECK-NOT: SharedInvokeInterfaceSlowPathARM64

    /// CHECK-START-RISCV64: void Main.$noinline$testTenInvokes(MyInterface) disassembly (after)
    /// CHECK: SharedInvokeInterfaceSlowPathRISCV64
    /// CHECK-NOT: SharedInvokeInterfaceSlowPathRISCV64
    public static void $noinline$testTenInvokes(MyInterface obj) {
        obj.$noinline$foo();
        obj.$noinline$foo();
        obj.$noinline$foo();
        obj.$noinline$foo();
        obj.$noinline$foo();
        obj.$noinline$foo();
        obj.$noinline$foo();
        obj.$noinline$foo();
        obj.$noinline$foo();
        obj.$noinline$foo();
    }
}
