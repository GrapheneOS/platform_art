/*
 * Copyright (C) 2019 The Android Open Source Project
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

/**
 * Test code generation for BoundsCheck.
 */
public class Main {
  // Constant index 0, variable length.
  /// CHECK-START-ARM64: int Main.constantIndex(int[]) disassembly (after)
  /// CHECK:                     BoundsCheck
  /// CHECK:                     cbz {{w\d+}}, #+0x{{[0-9a-f]+}} (addr 0x<<SLOW:[0-9a-f]+>>)
  /// CHECK:                     BoundsCheckSlowPathARM64
  /// CHECK-NEXT:                0x<<SLOW>>:

  // Potentially, for Arm32 this would also be cbz. However, for this particular test,
  // it is falling on the case where a cmp + beq is emitted.

  /// CHECK-START-ARM: int Main.constantIndex(int[]) disassembly (after)
  /// CHECK:                     BoundsCheck
  /// CHECK:                     cmp {{r\d+}}, #0
  /// CHECK:                     beq{{(\.w)?}} <<SLOW:0x[0-9a-f]+>>
  /// CHECK:                     BoundsCheckSlowPathARMVIXL
  /// CHECK-NEXT:                <<SLOW>>:
  public static int constantIndex(int[] a) {
    try {
      a[0] = 42;
    } catch (ArrayIndexOutOfBoundsException expected) {
      checkExceptionMessage(0, a.length, expected);
      return -1;
    }
    return a.length;
  }

  // Constant index 1, variable length.
  /// CHECK-START-ARM64: int Main.constantIndex1(int[]) disassembly (after)
  /// CHECK:                     BoundsCheck
  /// CHECK:                     cmp {{w\d+}}, #0x1
  /// CHECK:                     b.ls #+0x{{[0-9a-f]+}} (addr 0x<<SLOW:[0-9a-f]+>>)
  /// CHECK:                     BoundsCheckSlowPathARM64
  /// CHECK-NEXT:                0x<<SLOW>>:

  /// CHECK-START-ARM: int Main.constantIndex1(int[]) disassembly (after)
  /// CHECK:                     BoundsCheck
  /// CHECK:                     cmp {{r\d+}}, #1
  /// CHECK:                     bls{{(\.w)?}} <<SLOW:0x[0-9a-f]+>>
  /// CHECK:                     BoundsCheckSlowPathARMVIXL
  /// CHECK-NEXT:                <<SLOW>>:
  public static int constantIndex1(int[] a) {
    try {
      a[1] = 42;
    } catch (ArrayIndexOutOfBoundsException expected) {
      checkExceptionMessage(1, a.length, expected);
      return -1;
    }
    return a.length;
  }

  // Constant length, variable index.
  /// CHECK-START-ARM64: int Main.constantLength(int) disassembly (after)
  /// CHECK:                     BoundsCheck
  /// CHECK:                     cmp {{w\d+}}, #0xa
  /// CHECK:                     b.hs #+0x{{[0-9a-f]+}} (addr 0x<<SLOW:[0-9a-f]+>>)
  /// CHECK:                     BoundsCheckSlowPathARM64
  /// CHECK-NEXT:                0x<<SLOW>>:
  /// CHECK-START-ARM: int Main.constantLength(int) disassembly (after)
  /// CHECK:                     BoundsCheck
  /// CHECK:                     cmp {{r\d+}}, #10
  /// CHECK:                     bcs{{(\.w)?}} <<SLOW:0x[0-9a-f]+>>
  /// CHECK:                     BoundsCheckSlowPathARMVIXL
  /// CHECK-NEXT:                <<SLOW>>:
  public static int constantLength(int index) {
    int[] a = new int[10];
    try {
      a[index] = 1;
    } catch (ArrayIndexOutOfBoundsException expected) {
      checkExceptionMessage(index, 10, expected);
      return -1;
    }
    return index;
  }

  // Constant index and length, out of bounds access. Check that we only have
  // the slow path.
  /// CHECK-START-ARM64: int Main.constantIndexAndLength() disassembly (after)
  /// CHECK:                     BoundsCheck
  /// CHECK-NOT:                 cmp
  /// CHECK:                     b #+0x{{[0-9a-f]+}} (addr 0x<<SLOW:[0-9a-f]+>>)
  /// CHECK:                     BoundsCheckSlowPathARM64
  /// CHECK-NEXT:                0x<<SLOW>>:
  /// CHECK-START-ARM: int Main.constantIndexAndLength() disassembly (after)
  /// CHECK:                     BoundsCheck
  /// CHECK-NOT:                 cmp
  /// CHECK:                     b <<SLOW:0x[0-9a-f]+>>
  /// CHECK:                     BoundsCheckSlowPathARMVIXL
  /// CHECK-NEXT:                <<SLOW>>:
  public static int constantIndexAndLength() {
    try {
      int[] a = new int[5];
      a[10] = 42;
    } catch (ArrayIndexOutOfBoundsException expected) {
      checkExceptionMessage(10, 5, expected);
      if (!usingRI) {
        expectEquals("length=5; index=10", expected.getMessage());
      }
      return -1;
    }
    return 0;
  }

  // Test that we encode arguments correctly for faulting bounds check slow paths.
  // Currently, the argument payload is 6 bits and can be either a register number
  // or a signed constant. So we cover the following cases:
  // - Array length/index are max/min encodable signed constants (fit in 6 bits)
  // - Array length/index are non-encodable signed constants (larger than 5 bits):
  //   additional moves are generated in this case
  // - Array length/index are non-constant values

  /// CHECK-START-ARM64: int Main.encodableConstantMinIndexAndMaxLength() disassembly (after)
  /// CHECK:                     BoundsCheck
  /// CHECK-NEXT:                b
  /// CHECK:                     BoundsCheckSlowPathARM64
  /// CHECK-IF: os.environ.get('ART_USE_RESTRICTED_MODE') != 'true'
  /// CHECK-NEXT:                udf
  /// CHECK-FI:
  public static int encodableConstantMinIndexAndMaxLength() {
    try {
      int[] a = new int[15];
      a[-16] = 42;
    } catch (ArrayIndexOutOfBoundsException expected) {
      checkExceptionMessage(-16, 15, expected);
      return -1;
    }
    return 0;
  }

  /// CHECK-START-ARM64: int Main.nonEncodableConstantIndexAndLength() disassembly (after)
  /// CHECK:                     BoundsCheck
  /// CHECK-NEXT:                b
  /// CHECK:                     BoundsCheckSlowPathARM64
  /// CHECK-IF: os.environ.get('ART_USE_RESTRICTED_MODE') != 'true'
  /// CHECK-NEXT:                mov x16, #0xffffffffffffffef
  /// CHECK-NEXT:                mov x17, #0x10
  /// CHECK-NEXT:                udf
  /// CHECK-FI:
  public static int nonEncodableConstantIndexAndLength() {
    try {
      int[] a = new int[16];
      a[-17] = 42;
    } catch (ArrayIndexOutOfBoundsException expected) {
      checkExceptionMessage(-17, 16, expected);
      return -1;
    }
    return 0;
  }

  /// CHECK-START-ARM64: int Main.variableIndexAndLength(int[], int) disassembly (after)
  /// CHECK:                     BoundsCheck
  /// CHECK-NEXT:                cmp {{w\d+}}, {{w\d+}}
  /// CHECK:                     BoundsCheckSlowPathARM64
  /// CHECK-IF: os.environ.get('ART_USE_RESTRICTED_MODE') != 'true'
  /// CHECK-NEXT:                udf
  /// CHECK-FI:
  public static int variableIndexAndLength(int[] a, int index) {
    try {
      a[index] = 42;
    } catch (ArrayIndexOutOfBoundsException expected) {
      checkExceptionMessage(index, a.length, expected);
      return -1;
    }
    return 0;
  }

  // Test that the array length is correctly passed to the quick entry point on arm64.
  // The signal handler passes arguments to the quick entry point via the last core
  // registers up to and including x30. For the bounds check, the first argument
  // (array index) is passed in x29, and the second (array length) in x30.
  //
  // In this test, we try to ensure that the array length is placed in x29, which is
  // the last available register for register allocation. This verifies that we
  // correctly handle the situation where the set of registers encoded in UDF
  // intersects with the set of argument registers.

  /// CHECK-START-ARM64: int Main.$noinline$arrayLengthInLastRegisterArm64(int[], int[]) disassembly (after)
  /// CHECK:                     BoundsCheck
  /// CHECK-NEXT:                cmp w29, #0xf
  /// CHECK:                     BoundsCheckSlowPathARM64
  /// CHECK-IF: os.environ.get('ART_USE_RESTRICTED_MODE') != 'true'
  /// CHECK-NEXT:                udf
  /// CHECK-FI:
  public static int $noinline$arrayLengthInLastRegisterArm64(int[] a, int[] b) {
    // Perform enough loads from array "a" into local variables to fill all available
    // core registers. Registers are allocated from low to high numbers. To keep the
    // local variables live, they are used in the return statement in the same order
    // as they are defined, so variables with higher indices (and therefore registers
    // with higher numbers) are used later.
    //
    // If there are no free registers, the register allocator spills the register with
    // the latest use. Since higher-numbered registers are used later, the last
    // register will be spilled in this situation. As a result, the last local variable
    // (a28) will be allocated to the last available core register (x29 on arm64).
    int a0 = a[0];
    int a1 = a[1];
    int a2 = a[2];
    int a3 = a[3];
    int a4 = a[4];
    int a5 = a[5];
    int a6 = a[6];
    int a7 = a[7];
    int a8 = a[8];
    int a9 = a[9];
    int a10 = a[10];
    int a11 = a[11];
    int a12 = a[12];
    int a13 = a[13];
    int a14 = a[14];
    int a15 = a[15];
    int a16 = a[16];
    int a17 = a[17];
    int a18 = a[18];
    int a19 = a[19];
    int a20 = a[20];
    int a21 = a[21];
    int a22 = a[22];
    int a23 = a[23];
    int a24 = a[24];
    int a25 = a[25];
    int a26 = a[26];
    int a27 = a[27];
    int a28 = a[28];

    // Access array "b" instead of "a", as bounds checks on "a" are eliminated
    // and replaced with deoptimization.
    //
    // The array length should be materialized in the last available register.
    // The register allocator will spill a28, which is allocated to the last
    // available register, since it is used last in the return statement. The
    // array length will then be loaded into that register.
    //
    // Also, we load another value from "a" after accessing "b" and use it in
    // the return expression to keep the array "a" live.
    int value = b[15];
    int a29 = a[29];
    return value + a0 + a1 + a2 + a3 + a4 + a5 + a6 + a7 + a8 + a9 + a10 + a11 + a12 +
        a13 + a14 + a15 + a16 + a17 + a18 + a19 + a20 + a21 + a22 + a23 + a24 + a25 +
        a26 + a27 + a28 + a29;
  }

  public static int arrayLengthInLastRegisterArm64(int[] a, int[] b) {
    try {
      return $noinline$arrayLengthInLastRegisterArm64(a, b);
    } catch (ArrayIndexOutOfBoundsException expected) {
      checkExceptionMessage(15, b.length, expected);
      return -1;
    }
  }

  public static void main(String[] args) {
    // Check whether the test runs on ART or the JVM ("reference implementation" VM)
    // by checking for the presence of an ART-specific class.
    // We need to distinguish between them because we verify exception messages
    // that differ between ART and the JVM.
    try {
      Class.forName("dalvik.system.PathClassLoader");
    } catch (ClassNotFoundException e) {
      usingRI = true;
    }

    int[] a = new int[10];
    int[] b = new int[0];
    expectEquals(a.length, constantIndex(a));
    expectEquals(-1, constantIndex(b));
    expectEquals(a.length, constantIndex1(a));
    expectEquals(-1, constantIndex1(b));
    expectEquals(0, constantLength(0));
    expectEquals(9, constantLength(9));
    expectEquals(-1, constantLength(10));
    expectEquals(-1, constantLength(-2));
    expectEquals(-1, constantIndexAndLength());
    expectEquals(-1, encodableConstantMinIndexAndMaxLength());
    expectEquals(-1, nonEncodableConstantIndexAndLength());
    expectEquals(-1, variableIndexAndLength(a, 100));
    expectEquals(-1, arrayLengthInLastRegisterArm64(new int[30], b));
    System.out.println("passed");
  }

  private static void expectEquals(int expected, int result) {
    if (expected != result) {
      throw new Error("Expected: " + expected + ", found: " + result);
    }
  }

  private static void expectEquals(String expected, String result) {
    if (!expected.equals(result)) {
      throw new Error("Expected: " + expected + ", found: " + result);
    }
  }

  private static void checkExceptionMessage(int index, int length,
                                            ArrayIndexOutOfBoundsException exception) {
    // Message formats differ between ART and the JVM, so skip the check for the JVM.
    if (!usingRI) {
      expectEquals(String.format("length=%d; index=%d", length, index), exception.getMessage());
    }
  }

  // True if the test runs on the JVM (a "reference implementation" (RI) VM) instead of ART.
  static boolean usingRI = false;
}
