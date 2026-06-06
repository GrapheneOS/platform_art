/*
 * Copyright (C) 2022 The Android Open Source Project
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

import pkg1.A;
import pkg1.C;
import pkg1.C2;
import pkg1.C2I1;
import pkg1.C2I2;
import pkg1.CXI1;
import pkg1.CXI2;
import pkg1.I1;
import pkg2.B;
import pkg2.D;
import pkg2.D2;
import pkg2.D2I1;
import pkg2.D2I2;
import pkg2.DXI1;
import pkg2.DXI2;
import pkg2.I2;

public class Main {
    public static void main(String args[]) {
        // A single method signature can result in multiple vtable entries
        // when package-private methods from different packages are involved.
        // All classes here define the method `void foo()` but classes
        //     class pkg1.A { ... }
        //     class pkg2.B extends pkg1.A { ... }
        //     class pkg1.C extends pkg2.B { ... }
        //     class pkg2.D extends pkg1.C { ... }
        // define it as package-private and classes
        //     class pkg1.C2 extends pkg2.B { ... }
        //     class pkg2.D2 extends pkg1.C2 { ... }
        // define it as public, so that we can test different cases of overriding.

        A a = new A();
        a.callAFoo();  // pkg1.A.foo

        B b = new B();
        b.callAFoo();  // pkg1.A.foo (not overridden by pkg2.B.foo)
        b.callBFoo();  // pkg2.B.foo

        C c = new C();
        c.callAFoo();  // pkg1.C.foo (overriddes pkg1.A.foo)
        c.callBFoo();  // pkg2.B.foo (not overridden by pkg1.C.foo)
        c.callCFoo();  // pkg1.C.foo

        D d = new D();
        d.callAFoo();  // pkg1.C.foo (not overridden by pkg2.D.foo)
        d.callBFoo();  // pkg2.D.foo (overrides pkg2.B.foo)
        d.callCFoo();  // pkg1.C.foo (not overridden by pkg2.D.foo)
        d.callDFoo();  // pkg2.D.foo

        C2 c2 = new C2();
        c2.callAFoo();  // pkg1.C2.foo (overriddes pkg1.A.foo)
        c2.callBFoo();  // pkg2.B.foo (not overridden by pkg1.C2.foo)
        c2.callC2Foo();  // pkg1.C2.foo

        D2 d2 = new D2();
        d2.callAFoo();  // pkg2.D2.foo (overrides public pkg2.C2.foo which overrides pkg1.A.foo)
        d2.callBFoo();  // pkg2.D2.foo (overrides package-private pkg2.B.foo in the same package)
        d2.callC2Foo();  // pkg2.D2.foo (overrides public pkg2.C2.foo)
        d2.callD2Foo();  // pkg2.D2.foo

        // Interface methods always target the method in the most-derived class with implementation
        // even when package-private methods from different packages are involved.
        //
        // Test interface calls through the following interfaces:
        //    interface pkg1.I1 { ... }
        //    interface pkg2.I2 { ... }
        // that declare a public `void foo()` for concrete classes
        //    class pkg1.C2I1 extends pkg1.C2 implements pkg1.I1 {}
        //    class pkg1.C2I2 extends pkg1.C2 implements pkg2.I2 {}
        //    class pkg2.D2I1 extends pkg2.D2 implements pkg1.I1 {}
        //    class pkg2.D2I2 extends pkg2.D2 implements pkg2.I2 {}
        //    class pkg1.CXI1 extends pkg1.CX implements pkg1.I1 {}
        //    class pkg1.CXI2 extends pkg1.CX implements pkg2.I2 {}
        //    class pkg2.DXI1 extends pkg2.DX implements pkg1.I1 {}
        //    class pkg2.DXI2 extends pkg2.DX implements pkg2.I2 {}
        // with helper classes `pkg1.C2` and `pkg2.D2` from previous tests and helper class
        //    class pkg2.BX extends pkg1.A { ... }
        // defining a public `void foo()` but helper classes
        //    class pkg1.CX extends pkg2.BX { ... }
        //    class pkg2.DX extends pkg1.CX { ... }
        // defining a package-private `void foo()`. This is a compilation error in Java,
        // so we're using different definitions for `pkg1.I1`, `pkg2.I2` and `pkg2.BX` in
        // src/ for compiling other classes and in src2/ for their run-time definition.

        C2I1 c2i1 = new C2I1();
        I1.callI1Foo(c2i1);  // pkg1.C2.foo

        C2I2 c2i2 = new C2I2();
        I2.callI2Foo(c2i2);  // pkg1.C2.foo

        D2I1 d2i1 = new D2I1();
        I1.callI1Foo(d2i1);  // pkg1.D2.foo

        D2I2 d2i2 = new D2I2();
        I2.callI2Foo(d2i2);  // pkg1.D2.foo

        CXI1 cxi1 = new CXI1();
        try {
            I1.callI1Foo(cxi1);
        } catch (IllegalAccessError expected) {
            System.out.println("Caught IllegalAccessError");
        }

        CXI2 cxi2 = new CXI2();
        try {
            I2.callI2Foo(cxi2);
        } catch (IllegalAccessError expected) {
            System.out.println("Caught IllegalAccessError");
        }

        DXI1 dxi1 = new DXI1();
        try {
            I1.callI1Foo(dxi1);
        } catch (IllegalAccessError expected) {
            System.out.println("Caught IllegalAccessError");
        }

        DXI2 dxi2 = new DXI2();
        try {
            I2.callI2Foo(dxi2);
        } catch (IllegalAccessError expected) {
            System.out.println("Caught IllegalAccessError");
        }

        InheritingProtectedAbstract ipa = new InheritingProtectedAbstract();
        try {
            I1.callI1Foo(ipa);
        } catch (IllegalAccessError expected) {
            System.out.println("Caught IllegalAccessError");
        }

        // Test wrongly overriding final methods.
        try {
            pkg1.OverrideFinal of = new pkg1.OverrideFinal();
            of.bar();
            System.out.println("Failed: Expected LinkageError for OverrideFinal");
        } catch (LinkageError expected) {
            System.out.println("Caught expected LinkageError for OverrideFinal");
        }

        // Test overriding final method with another final method.
        try {
            pkg1.FinalOverrideFinal fof = new pkg1.FinalOverrideFinal();
            fof.bar();
            System.out.println("Failed: Expected LinkageError for FinalOverrideFinal");
        } catch (LinkageError expected) {
            System.out.println("Caught expected LinkageError for FinalOverrideFinal");
        }

        // Test same-signature final methods that are not overridden.
        // Since PackagePrivateFinalSuper is in pkg1 and NoOverrideFinal is in pkg2,
        // NoOverrideFinal.bar() does not override the package-private final
        // PackagePrivateFinalSuper.bar().
        pkg2.NoOverrideFinal nof = new pkg2.NoOverrideFinal();
        nof.bar();

        // Test overriding a final method that itself overrides a non-final method in a superclass.
        try {
            pkg1.OverridingFinalOverride ts = new pkg1.OverridingFinalOverride();
            ts.foo();
            System.out.println("Failed: Expected LinkageError for OverridingFinalOverride");
        } catch (LinkageError expected) {
            System.out.println("Caught expected LinkageError for OverridingFinalOverride");
        }

        // Test package-private final method overriding combinations.

        // Combination 1: CF / DF
        // CF extends B (pkg2). CF.foo() is package-private final in pkg1.
        // DF extends CF. DF.foo() is package-private final in pkg2.
        // Since CF and DF are in different packages, DF.foo() does not override CF.foo().
        // Since B and DF are in the same package (pkg2), DF.foo() overrides B.foo().
        // B.foo() is package-private non-final, so overriding it is valid.
        // CF.foo() does not override B.foo() because they are in different packages.
        // All of these should succeed.
        pkg1.CF cf = new pkg1.CF();
        cf.callAFoo();
        cf.callBFoo();
        cf.callCFFoo();

        pkg2.DF df = new pkg2.DF();
        df.callAFoo();
        df.callBFoo();
        df.callCFFoo();
        df.callDFFoo();

        // Combination 2: BF / C3 / D3
        // BF extends A (pkg1). BF.foo() is package-private final in pkg2.
        // C3 extends BF. C3.foo() is package-private in pkg1.
        // D3 extends C3. D3.foo() is package-private in pkg2.

        // Test BF: should succeed.
        pkg2.BF bf = new pkg2.BF();
        bf.callAFoo();
        bf.callBFFoo();

        // Test C3: should succeed. BF.foo() is final but package-private in pkg2,
        // so C3.foo() in pkg1 does not override it.
        pkg1.C3 c3 = new pkg1.C3();
        c3.callAFoo();
        c3.callBFFoo();
        c3.callC3Foo();

        // Test D3: should fail with LinkageError. D3.foo() is in pkg2, so it attempts
        // to override the package-private final BF.foo() which is also in pkg2.
        try {
            pkg2.D3 d3 = new pkg2.D3();
            d3.callD3Foo();
            System.out.println("Failed: Expected LinkageError for D3");
        } catch (LinkageError expected) {
            System.out.println("Caught expected LinkageError for D3");
        }

        // Combination 3: AF / B4 / C4 / C4F
        // AF.foo() is package-private final in pkg1.
        // B4 extends AF. B4.foo() is package-private in pkg2.
        // C4 extends B4. C4.foo() is package-private in pkg1.
        // C4F extends B4. C4F.foo() is package-private final in pkg1.

        // Test AF: should succeed.
        pkg1.AF af = new pkg1.AF();
        af.callAFFoo();

        // Test B4: should succeed. AF.foo() is final but package-private in pkg1,
        // so B4.foo() in pkg2 does not override it.
        pkg2.B4 b4 = new pkg2.B4();
        b4.callAFFoo();
        b4.callB4Foo();

        // Test C4: should fail with LinkageError. C4.foo() is in pkg1, so it attempts
        // to override the package-private final AF.foo() which is also in pkg1.
        try {
            pkg1.C4 c4 = new pkg1.C4();
            c4.callC4Foo();
            System.out.println("Failed: Expected LinkageError for C4");
        } catch (LinkageError expected) {
            System.out.println("Caught expected LinkageError for C4");
        }

        // Test C4F: should fail with LinkageError. C4F.foo() is in pkg1, so it attempts
        // to override the package-private final AF.foo() which is also in pkg1.
        try {
            pkg1.C4F c4f = new pkg1.C4F();
            c4f.callC4FFoo();
            System.out.println("Failed: Expected LinkageError for C4F");
        } catch (LinkageError expected) {
            System.out.println("Caught expected LinkageError for C4F");
        }

        // Combination 4: C2F / D2F
        // C2F extends B (pkg2). C2F.foo() is public final in pkg1.
        // D2F extends C2F. D2F.foo() is public final in pkg2.

        // Test C2F: should succeed.
        pkg1.C2F c2f = new pkg1.C2F();
        c2f.callAFoo();
        c2f.callBFoo();
        c2f.callC2FFoo();

        // Test D2F: should fail with LinkageError because D2F.foo() attempts to override
        // the public final C2F.foo().
        try {
            pkg2.D2F d2f = new pkg2.D2F();
            d2f.callD2FFoo();
            System.out.println("Failed: Expected LinkageError for D2F");
        } catch (LinkageError expected) {
            System.out.println("Caught expected LinkageError for D2F");
        }
    }
}
