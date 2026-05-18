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

import java.lang.invoke.MethodHandle;
import java.lang.invoke.MethodHandles;
import java.lang.invoke.MethodType;

// Case 1: Basic public final method
class Super {
    public static boolean called = false;
    public final void foo() {
        called = true;
    }
}

class Sub extends Super {
    // Inherits foo()
}

// Case 2: Protected and Package-Private final methods
class AccessModifiers {
    public static boolean protectedCalled = false;
    public static boolean packageCalled = false;

    protected final void protectedFinal() {
        protectedCalled = true;
    }
    final void packageFinal() {
        packageCalled = true;
    }
}

class AccessModifiersSub extends AccessModifiers {
    // Inherits protectedFinal and packageFinal
}

// Case 3: Final override of non-final method (stays in vtable)
class OverridingBase {
    public static boolean baseCalled = false;
    public void nonFinal() {
        baseCalled = true;
    }
}

class FinalOverride extends OverridingBase {
    public static boolean overrideCalled = false;
    @Override
    public final void nonFinal() {
        overrideCalled = true;
    }
}

// Case 4: Final class (methods are implicitly final and omitted from vtable)
final class FinalClass {
    public static boolean called = false;
    public void foo() {
        called = true;
    }
}

public class Main {
    public static void main(String[] args) throws Throwable {
        // Case 1: Basic public final method lookup on Super and invoke with Sub receiver
        {
            Super s = new Sub();
            Super.called = false;
            MethodHandle mh = MethodHandles.lookup().findVirtual(
                Super.class, "foo", MethodType.methodType(void.class));
            mh.invokeExact(s);
            if (!Super.called) {
                throw new RuntimeException("Case 1 failed: foo was not called");
            }
        }

        // Case 1B: Lookup inherited final method directly on Sub class and invoke
        {
            Sub s = new Sub();
            Super.called = false;
            MethodHandle mh = MethodHandles.lookup().findVirtual(
                Sub.class, "foo", MethodType.methodType(void.class));
            mh.invokeExact(s);
            if (!Super.called) {
                throw new RuntimeException("Case 1B failed: foo was not called on Sub");
            }
        }

        // Case 2: Protected and Package-Private final methods
        {
            AccessModifiersSub s = new AccessModifiersSub();

            // Protected final lookup on base class
            AccessModifiers.protectedCalled = false;
            MethodHandle mhProtected = MethodHandles.lookup().findVirtual(
                AccessModifiers.class, "protectedFinal",
                MethodType.methodType(void.class));
            mhProtected.invokeExact((AccessModifiers) s);
            if (!AccessModifiers.protectedCalled) {
                throw new RuntimeException("Case 2A failed: protectedFinal not called");
            }

            // Protected final lookup on subclass directly
            AccessModifiers.protectedCalled = false;
            MethodHandle mhProtectedSub = MethodHandles.lookup().findVirtual(
                AccessModifiersSub.class, "protectedFinal",
                MethodType.methodType(void.class));
            mhProtectedSub.invokeExact(s);
            if (!AccessModifiers.protectedCalled) {
                throw new RuntimeException(
                    "Case 2B failed: protectedFinal on subclass not called");
            }

            // Package final lookup on base class
            AccessModifiers.packageCalled = false;
            MethodHandle mhPackage = MethodHandles.lookup().findVirtual(
                AccessModifiers.class, "packageFinal",
                MethodType.methodType(void.class));
            mhPackage.invokeExact((AccessModifiers) s);
            if (!AccessModifiers.packageCalled) {
                throw new RuntimeException("Case 2C failed: packageFinal not called");
            }

            // Package final lookup on subclass directly
            AccessModifiers.packageCalled = false;
            MethodHandle mhPackageSub = MethodHandles.lookup().findVirtual(
                AccessModifiersSub.class, "packageFinal",
                MethodType.methodType(void.class));
            mhPackageSub.invokeExact(s);
            if (!AccessModifiers.packageCalled) {
                throw new RuntimeException(
                    "Case 2D failed: packageFinal on subclass not called");
            }
        }

        // Case 3: Final override of a non-final method (retains vtable slot)
        {
            FinalOverride s = new FinalOverride();

            // Lookup non-final on base class, invoke with subclass receiver
            // (should dispatch to final override)
            OverridingBase.baseCalled = false;
            FinalOverride.overrideCalled = false;
            MethodHandle mhBase = MethodHandles.lookup().findVirtual(
                OverridingBase.class, "nonFinal",
                MethodType.methodType(void.class));
            mhBase.invokeExact((OverridingBase) s);
            if (!FinalOverride.overrideCalled || OverridingBase.baseCalled) {
                throw new RuntimeException(
                    "Case 3A failed: nonFinal did not dispatch to FinalOverride");
            }

            // Lookup final override on subclass directly
            OverridingBase.baseCalled = false;
            FinalOverride.overrideCalled = false;
            MethodHandle mhOverride = MethodHandles.lookup().findVirtual(
                FinalOverride.class, "nonFinal",
                MethodType.methodType(void.class));
            mhOverride.invokeExact(s);
            if (!FinalOverride.overrideCalled || OverridingBase.baseCalled) {
                throw new RuntimeException(
                    "Case 3B failed: final override was not called directly");
            }
        }

        // Case 4: Final class
        {
            FinalClass s = new FinalClass();
            FinalClass.called = false;

            MethodHandle mh = MethodHandles.lookup().findVirtual(
                FinalClass.class, "foo", MethodType.methodType(void.class));
            mh.invokeExact(s);
            if (!FinalClass.called) {
                throw new RuntimeException("Case 4 failed: final class foo not called");
            }
        }
    }
}
