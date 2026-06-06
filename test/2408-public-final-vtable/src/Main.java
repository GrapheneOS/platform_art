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
import java.lang.reflect.Method;

public class Main {
  public static void main(String[] args) throws Throwable {
    boolean isDalvik = true;
    try {
      Class.forName("dalvik.system.PathClassLoader");
    } catch (ClassNotFoundException e) {
      isDalvik = false;
    }

    if (isDalvik) {
      System.loadLibrary(args[0]);
      try {
        testVTableLengths();
      } catch (Error e) {
        System.out.println(e.getMessage());
      }
    } else {
      System.out.println("JNI_OnLoad called");
    }

    testFunctionality();

    System.out.println("Passed");
  }

  private static void testVTableLengths() {
    int emptyLength = getVTableLength(Empty.class);

    // 1. Basic final methods exclusion.
    // Base adds 10 public final methods (excluded) and 2 non-final (included).
    expectVTableLength(Base.class, emptyLength + 2, "Base");

    // 2. Inheritance of final methods.
    // Derived inherits 10 final (excluded), overrides 1 non-final (no change),
    // adds 2 non-final (+2).
    // The added methods are nonFinalDerived1() and testSuper().
    expectVTableLength(Derived.class, emptyLength + 4, "Derived");

    // 3. Protected and Package-Private final methods should also be excluded.
    // Adds: 1 protected final, 1 package-private final, 1 public non-final.
    expectVTableLength(AccessModifiers.class, emptyLength + 1, "AccessModifiers");

    // 4. Abstract classes.
    // AbstractBase: 1 abstract (+1), 1 public final (excluded).
    expectVTableLength(AbstractBase.class, emptyLength + 1, "AbstractBase");
    // ConcreteSub: overrides 1 abstract (no change), inherits 1 final (excluded).
    expectVTableLength(ConcreteSub.class, emptyLength + 1, "ConcreteSub");

    // 5. Interface implementation.
    // Implementer: implements 1 interface method as final.
    // Even if final, it satisfies an interface requirement. Our optimization successfully
    // removes it from the vtable because SetupInterfaceMethods resolves it via the hierarchy
    // and populates the iftable/IMT directly, allowing invoke-interface to
    // work without a vtable slot.
    expectVTableLength(Implementer.class, emptyLength, "Implementer");

    // 6. Non-final in super, final in sub.
    // FinalOverride: overrides nonFinal() from OverridingFinal as final.
    // It MUST be in the vtable because it's at the same vtable index as its super's method.
    expectVTableLength(OverridingFinal.class, emptyLength + 1, "OverridingFinal");
    expectVTableLength(FinalOverride.class, emptyLength + 1, "FinalOverride");

    // 7. Signature Polymorphic Methods.
    // MethodHandle.invokeExact and invoke are final and are optimized out of the
    // vtable (assigned kVTableIndexNonOverridable). This is safe because signature-polymorphic
    // methods are invoked via invoke-polymorphic, bypassing the vtable. Even if virtual dispatch
    // is somehow used (e.g., via custom bytecode), Class::FindVirtualMethodForVirtual handles
    // final methods by returning them directly, bypassing the vtable.
    testSignaturePolymorphicVTable();
  }

  private static void testSignaturePolymorphicVTable() {
    try {
      MethodHandle.class.getDeclaredMethod("invokeExact", Object[].class);
      // We can't easily get the vtable index from Java, but since it is optimized out
      // of the vtable (index is kVTableIndexNonOverridable), we verify that it can still
      // be found via reflection and linked correctly without causing any crashes.
    } catch (NoSuchMethodException e) {
      throw new Error("Could not find MethodHandle.invokeExact");
    }
  }

  private static void testFunctionality() throws Throwable {
    Base b = new Base();
    Derived d = new Derived();
    Base bd = d;

    // Verify virtual dispatch still works for "excluded" final methods.
    b.foo00();
    d.foo00();
    bd.foo00();

    // Verify invoke-super.
    d.testSuper();

    // Verify Reflection.
    Method m = Base.class.getDeclaredMethod("foo01");
    m.invoke(b);
    m.invoke(d);

    // Verify Method Handles.
    MethodHandle mh = MethodHandles.lookup().findVirtual(
        Base.class, "foo02", MethodType.methodType(void.class));
    mh.invoke(b);
    mh.invoke(d);

    // Verify other modifiers.
    AccessModifiers am = new AccessModifiers();
    am.protectedFinal();
    am.packageFinal();

    // Verify abstract/concrete.
    ConcreteSub cs = new ConcreteSub();
    cs.abstractMethod();
    cs.finalInAbstract();

    // Verify interface.
    Implementer impl = new Implementer();
    impl.interfaceMethod();
    Interface i = impl;
    i.interfaceMethod();

    // Verify virtual calls resolved to a final method in subclass hierarchy.
    OverridingFinal of = new OverridingFinal();
    FinalOverride fo = new FinalOverride();
    OverridingFinal offo = fo;

    // Virtual call to non-final method (allowed).
    of.nonFinal();
    // Virtual call resolved to a final method in subclass (devirtualized/allowed).
    fo.nonFinal();
    // Virtual call resolved to a final method in subclass hierarchy (devirtualized/allowed).
    offo.nonFinal();
  }

  private static void expectVTableLength(Class<?> c, int expected, String name) {
    int actual = getVTableLength(c);
    if (actual != expected) {
      throw new Error(
          "VTable length mismatch for " + name + ": expected " + expected + ", found " + actual);
    }
  }

  static class Empty {}

  static class Base {
    public final void foo00() { System.out.println("Base: foo00"); }
    public final void foo01() { System.out.println("Base: foo01"); }
    public final void foo02() { System.out.println("Base: foo02"); }
    public final void foo03() { System.out.println("Base: foo03"); }
    public final void foo04() { System.out.println("Base: foo04"); }
    public final void foo05() { System.out.println("Base: foo05"); }
    public final void foo06() { System.out.println("Base: foo06"); }
    public final void foo07() { System.out.println("Base: foo07"); }
    public final void foo08() { System.out.println("Base: foo08"); }
    public final void foo09() { System.out.println("Base: foo09"); }

    public void nonFinalBase1() { System.out.println("Base: nonFinalBase1"); }
    public void nonFinalBase2() { System.out.println("Base: nonFinalBase2"); }
  }

  static class Derived extends Base {
    @Override
    public void nonFinalBase1() { System.out.println("Derived: nonFinalBase1"); }
    public void nonFinalDerived1() { System.out.println("Derived: nonFinalDerived1"); }

    public void testSuper() {
      super.foo00();
    }
  }

  static class AccessModifiers {
    protected final void protectedFinal() {
      System.out.println("AccessModifiers: protectedFinal");
    }
    final void packageFinal() { System.out.println("AccessModifiers: packageFinal"); }
    public void publicNonFinal() { System.out.println("AccessModifiers: publicNonFinal"); }
  }

  static abstract class AbstractBase {
    public abstract void abstractMethod();
    public final void finalInAbstract() { System.out.println("AbstractBase: finalInAbstract"); }
  }

  static class ConcreteSub extends AbstractBase {
    @Override
    public void abstractMethod() { System.out.println("ConcreteSub: abstractMethod"); }
  }

  interface Interface {
    void interfaceMethod();
  }

  static class Implementer implements Interface {
    @Override
    public final void interfaceMethod() { System.out.println("Implementer: interfaceMethod"); }
  }

  static class OverridingFinal {
    public void nonFinal() { System.out.println("OverridingFinal: nonFinal"); }
  }

  static class FinalOverride extends OverridingFinal {
    @Override
    public final void nonFinal() { System.out.println("FinalOverride: nonFinal"); }
  }

  public static native int getVTableLength(Class<?> c);
}
