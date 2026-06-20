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
    static sealed class Base permits A, B, C {
        public int foo() { return 1; }
    }

    static final class A extends Base {
        public int foo() { return 2; }
    }

    static non-sealed class B extends Base {
        public int foo() { return 3; }
    }

    static sealed class C extends Base permits CFinal {
        public int foo() { return 4; }
    }

    static final class CFinal extends C {
        public int foo() { return 5; }
    }

    static void assertEquals(int expected, int value) {
        if (expected != value) {
            throw new Error("Expected " + expected + ", got " + value);
        }
    }

    public static void main(String[] args) throws Exception {
        if (!com.android.art.flags.Flags.enforcePermittedSubclassesChecks()) {
            return;
        }

        assertEquals(1, new Base().foo());
        assertEquals(2, new A().foo());
        assertEquals(3, new B().foo());
        assertEquals(4, new C().foo());
        assertEquals(5, new CFinal().foo());

        {
            Class<?> c = Class.forName("SuperClassWithFalsePermitted");
            Method m = c.getMethod("foo");
            assertEquals(1, (int)m.invoke(c.newInstance()));

            c = Class.forName("FalsePermitted");
            m = c.getMethod("foo");
            assertEquals(2, (int)m.invoke(c.newInstance()));
        }

        {
            Class<?> c = Class.forName("SuperClass");
            Method m = c.getMethod("foo");
            assertEquals(1, (int)m.invoke(c.newInstance()));

            c = Class.forName("SubClass");
            m = c.getMethod("foo");
            assertEquals(2, (int)m.invoke(c.newInstance()));

            try {
                c = Class.forName("FakeSubClass");
                throw new Error("Expected VerifyError when loading FakeSubClass");
            } catch (VerifyError e) {
            }
        }

        // Test sealed interface with permitted and unauthorized implementations.
        {
            Class<?> c = Class.forName("SealedInterface");
            // We can't instantiate an interface, but we can load it.

            c = Class.forName("PermittedImpl");
            Method m = c.getMethod("bar");
            assertEquals(4, (int)m.invoke(c.newInstance()));

            try {
                c = Class.forName("UnauthorizedImpl");
                throw new Error("Expected VerifyError when loading UnauthorizedImpl");
            } catch (VerifyError e) {
            }
        }

        // Test package mismatch for subclasses (parent class).
        {
            Class<?> c = Class.forName("p1.SealedParent");
            // Should succeed to load subclass in different package if it is public.
            c = Class.forName("p2.SubClassPackageMismatchPublic");
            Method m = c.getMethod("foo");
            assertEquals(3, (int)m.invoke(c.newInstance()));

            // Should fail to load subclass in different package if it is package-private.
            try {
                c = Class.forName("p2.SubClassPackageMismatch");
                throw new Error("Expected VerifyError when loading p2.SubClassPackageMismatch");
            } catch (VerifyError e) {
            }
        }

        // Test package mismatch for interface implementations.
        {
            Class<?> c = Class.forName("p1.SealedInterfacePackage");
            // Should succeed to load impl in different package if it is public.
            c = Class.forName("p2.ImplPackageMismatchPublic");
            Method m = c.getMethod("bar");
            assertEquals(3, (int)m.invoke(c.newInstance()));

            // Should fail to load impl in different package if it is package-private.
            try {
                c = Class.forName("p2.ImplPackageMismatch");
                throw new Error("Expected VerifyError when loading p2.ImplPackageMismatch");
            } catch (VerifyError e) {
            }
        }
    }
}
