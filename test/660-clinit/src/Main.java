/*
 * Copyright 2017 The Android Open Source Project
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

import java.util.*;

public class Main {

  public static void main(String[] args) throws Exception {
    System.loadLibrary(args[0]);

    if (!checkAppImageLoaded("660-clinit")) {
      System.out.println("AppImage not loaded.");
    }

    expectInImagePreInit(ClInit.class);
    expectInImagePreInit(A.class);
    expectInImagePreInit(E.class);
    expectInImageNotPreInit(B.class);
    expectInImageNotPreInit(C.class);
    expectInImageNotPreInit(G.class);
    expectInImageNotPreInit(Gs.class);
    expectNotInImageNotPreInit(Gss.class);

    expectInImagePreInit(InvokeStatic.class);

    expectInImageNotPreInit(Add.class);
    expectInImageNotPreInit(Mul.class);
    expectInImagePreInit(ObjectRef.class);

    expectInImageNotPreInit(ClinitE.class);
    expectInImagePreInit(ClassRefToUninitialized.class);
    expectInImageNotPreInit(ObjectRefToUninitialized.class);

    expectNotInImageNotPreInit(AotUnresolvedClass.class);
    expectInImageNotPreInit(ClassRefToUnresolved.class);
    expectNotInImageNotPreInit(IndirectDepOnUnresolved1.class);
    expectInImageNotPreInit(IndirectDepOnUnresolved2.class);
    expectInImageNotPreInit(IndirectDepOnUnresolved3.class);

    expectInImageNotPreInit(Print.class);

    Print p = new Print();
    Gs gs = new Gs();

    A x = new A();
    System.out.println("A.a: " + A.a);

    B y = new B();
    C z = new C();
    System.out.println("A.a: " + A.a);
    System.out.println("B.b: " + B.b);
    System.out.println("C.c: " + C.c);

    ClInit c = new ClInit();
    int aa = c.a;

    System.out.println("X: " + c.getX());
    System.out.println("Y: " + c.getY());
    System.out.println("str: " + c.str);
    System.out.println("ooo: " + c.ooo);
    System.out.println("Z: " + c.getZ());
    System.out.println("A: " + c.getA());
    System.out.println("AA: " + aa);

    if (c.a != 101) {
      System.out.println("a != 101");
    }

    try {
      ClinitE e = new ClinitE();
    } catch (Error err) { }

    return;
  }

  static void expectInImagePreInit(Class<?> klass) {
    if (!checkAppImageContains(klass)) {
      System.out.println(klass.getName() + " is not in app image!");
    } else if (!checkInitialized(klass)) {
      System.out.println(klass.getName() + " should be initialized!");
    }
  }

  static void expectInImageNotPreInit(Class<?> klass) {
    if (!checkAppImageContains(klass)) {
      System.out.println(klass.getName() + " is not in app image!");
    } else if (checkInitialized(klass)) {
      System.out.println(klass.getName() + " should not be initialized!");
    }
  }

  static void expectNotInImageNotPreInit(Class<?> klass) {
    if (checkAppImageContains(klass)) {
      System.out.println(klass.getName() + " should not be in app image!");
    } else if (checkInitialized(klass)) {
      System.out.println(klass.getName() + " should not be initialized!");
    }
  }

  public static native boolean checkAppImageLoaded(String name);
  public static native boolean checkAppImageContains(Class<?> klass);
  public static native boolean checkInitialized(Class<?> klass);
}

enum Day {
    SUNDAY, MONDAY, TUESDAY, WEDNESDAY,
    THURSDAY, FRIDAY, SATURDAY
}

class ClInit {

  static String ooo = "OoooooO";
  static String str;
  static int z;
  static int x, y;
  public static volatile int a = 100;

  static {
    StringBuilder sb = new StringBuilder();
    sb.append("Hello ");
    sb.append("World!");
    str = sb.toString();

    z = 0xFF;
    z += 0xFF00;
    z += 0xAA0000;

    for(int i = 0; i < 100; i++) {
      x += i;
    }

    y = x;
    for(int i = 0; i < 40; i++) {
      y += i;
    }
  }

  int getX() {
    return x;
  }

  int getZ() {
    return z;
  }

  int getY() {
    return y;
  }

  int getA() {
    return a;
  }
}

class A {
  public static int a = 2;
  static {
    a = 5;  // self-updating, pass
  }
}

class B {
  public static int b;
  static {
    A.a = 10;  // write other's static field, fail
    b = A.a;   // read other's static field, fail
  }
}

class C {
  public static int c;
  static {
    c = A.a; // read other's static field, fail
  }
}

class E {
  public static final int e;
  static {
    e = 100;
  }
}

class G {
  static G g;
  static int i;
  static {
    g = new Gss(); // fail because recursive dependency
    i = A.a;  // read other's static field, fail
  }
}

// Gs will be successfully initialized as G's status is initializing at that point, which will
// later aborted but Gs' transaction is already committed.
// Instantiation of Gs will fail because we try to invoke G's <init>
// but G's status will be StatusVerified. INVOKE_DIRECT will not initialize class.
class Gs extends G {}  // fail because super class can't be initialized
class Gss extends Gs {}

// Image class (in profile). Initialized (contains references to classes `Add` and `Mull` which are
// added to image classes as dependencies).
class ObjectRef {
  static Class<?> klazz[] = new Class<?>[]{Add.class, Mul.class};
}

// Image class (in profile). Initialized (contains a reference to non-initialized image class).
class ClassRefToUninitialized {
  static Class<?> k;
  static {
    k = ClinitE.class;
  }
}

// Image class (in profile).
// Uninitialized due to a reference to object of non-initialized image class.
class ObjectRefToUninitialized {
  static ClinitE e;
  static {
    e = new ClinitE();
  }
}

// Image class (in profile). Non-initialized due to a reference to non-image unresolved class.
class ClassRefToUnresolved {
  static Class<?> k = AotUnresolvedClass.class;
}

// Non-image class (non-profile).
// Uninitialized due to indirect dependency on `AotUnresolvedClass` via super links / static fields.
class IndirectDepOnUnresolved1 extends ClassRefToUnresolved {}

// Image class (non-profile but pulled in by dependency from `IndirectDepOnUnresolved3`).
// Uninitialized due to indirect dependency on `AotUnresolvedClass` via super links / static fields.
class IndirectDepOnUnresolved2 {
  static IndirectDepOnUnresolved1 dep = new IndirectDepOnUnresolved1();
}

// Image class (in profile).
// Uninitialized due to indirect dependency on `AotUnresolvedClass` via super links/static fields.
class IndirectDepOnUnresolved3 extends IndirectDepOnUnresolved2 {}

// Non-profile, but added to image classes by dependency.
class Add {
  static int exec(int a, int b) {
    return a + b;
  }
}

class InImage {
  static int exec(int a, int b) {
    return a + b;
  }
}

// test of INVOKE_STATIC instruction
class InvokeStatic {
  static int a;
  static int b;
  static {
    a = InImage.exec(10, 20);
    b = InImage.exec(10, 20);
  }
}

// Non-profile, but added to image classes by dependency.
class Mul {
  static int exec(int a, int b) {
    return a * b;
  }
}

class ClinitE {
  static {
    if (Math.sin(3) < 0.5) {
      // throw anyway, can't initialized
      throw new ExceptionInInitializerError("Can't initialize this class!");
    }
  }
}

// fail because JNI
class Print {
  static {
    System.out.println("hello world");
  }
}
