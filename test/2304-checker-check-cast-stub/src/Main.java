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

// Interface checks
interface I1 {}
interface I2 {}
class ClassOneInterface implements I1 {}
class ClassTwoInterfaces implements I1, I2 {}

// Abstract class checks
abstract class AbstractClass {}
class SubClass extends AbstractClass {}

// Class hierarchy checks
class GrandParent {}
class Parent extends GrandParent {}
class Child extends Parent {}

// Array object checks
class CustomObject extends Object {}

public class Main {
    public static void main(String[] args) {
        $noinline$testInterfaceCheckCast();
        $noinline$testAbstractClassCasts();
        $noinline$testClassHierarchyCasts();
        $noinline$testArrayObjectCasts();
    }

    public static void $noinline$testAbstractClassCasts() {
        SubClass sub = new SubClass();
        $noinline$testAbstractClassCheckCast(sub);
        try {
            $noinline$testAbstractClassCheckCast(new ClassOneInterface());
            throw new RuntimeException("Expected ClassCastException");
        } catch (ClassCastException e) {
            // Expected
        }
    }

    public static void $noinline$testClassHierarchyCasts() {
        Child child = new Child();
        $noinline$testClassHierarchyCheckCast(child);
        try {
            $noinline$testClassHierarchyCheckCast(new ClassOneInterface());
            throw new RuntimeException("Expected ClassCastException");
        } catch (ClassCastException e) {
            // Expected
        }
    }

    public static void $noinline$testArrayObjectCasts() {
        SubClass[] arr = new SubClass[1];
        $noinline$testArrayObjectCheckCast(arr);
        try {
            $noinline$testArrayObjectCheckCast(new Object());
            throw new RuntimeException("Expected ClassCastException");
        } catch (ClassCastException e) {
            // Expected
        }
    }

    public static void $noinline$testInterfaceCheckCast() {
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

    /// CHECK-START-ARM64: void Main.$noinline$testAbstractClassCheckCast(java.lang.Object) disassembly (after)
    /// CHECK: CheckCast check_kind:abstract_class_check
    /// CHECK-NEXT: cbz
    /// CHECK-NEXT: bl #+0x0

    /// CHECK-START-ARM64: void Main.$noinline$testAbstractClassCheckCast(java.lang.Object) disassembly (after)
    /// CHECK-NOT: TypeCheckSlowPathARM64
    public static void $noinline$testAbstractClassCheckCast(Object obj) {
        AbstractClass ac = (AbstractClass) obj;
    }

    /// CHECK-START-ARM64: void Main.$noinline$testClassHierarchyCheckCast(java.lang.Object) disassembly (after)
    /// CHECK: CheckCast check_kind:class_hierarchy_check
    /// CHECK-NEXT: cbz
    /// CHECK-NEXT: bl #+0x0

    /// CHECK-START-ARM64: void Main.$noinline$testClassHierarchyCheckCast(java.lang.Object) disassembly (after)
    /// CHECK-NOT: TypeCheckSlowPathARM64
    public static void $noinline$testClassHierarchyCheckCast(Object obj) {
        Parent p = (Parent) obj;
    }

    /// CHECK-START-ARM64: void Main.$noinline$testArrayObjectCheckCast(java.lang.Object) disassembly (after)
    /// CHECK: CheckCast check_kind:array_object_check
    /// CHECK-NEXT: cbz
    /// CHECK-NEXT: bl #+0x0

    /// CHECK-START-ARM64: void Main.$noinline$testArrayObjectCheckCast(java.lang.Object) disassembly (after)
    /// CHECK-NOT: TypeCheckSlowPathARM64
    public static void $noinline$testArrayObjectCheckCast(Object obj) {
        Object[] arr = (Object[]) obj;
    }

    /// CHECK-START-ARM64: void Main.$noinline$testCustomArrayObjectCheckCast(java.lang.Object) disassembly (after)
    /// CHECK: CheckCast check_kind:array_object_check
    /// CHECK-NEXT: cbz
    /// CHECK-NEXT: bl #+0x0

    /// CHECK-START-ARM64: void Main.$noinline$testCustomArrayObjectCheckCast(java.lang.Object) disassembly (after)
    /// CHECK-NOT: TypeCheckSlowPathARM64
    public static void $noinline$testCustomArrayObjectCheckCast(Object obj) {
        CustomObject[] arr = (CustomObject[]) obj;
    }
}
