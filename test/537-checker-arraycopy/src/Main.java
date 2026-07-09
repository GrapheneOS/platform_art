/*
 * Copyright (C) 2015 The Android Open Source Project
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


public class Main {
  private char[] arrChar;
  private byte[] arrByte;
  private int[] arrInt;
  private float[] arrFloat;

  public static void main(String[] args) {
    arraycopy();
    try {
      arraycopy(new Object());
      throw new Error("Should not be here");
    } catch (ArrayStoreException ase) {
      // Ignore.
    }
    try {
      arraycopy(null);
      throw new Error("Should not be here");
    } catch (NullPointerException npe) {
      // Ignore.
    }

    try {
      arraycopy(new Object[1]);
      throw new Error("Should not be here");
    } catch (ArrayIndexOutOfBoundsException aiooe) {
      // Ignore.
    }

    arraycopy(new Object[2]);
    arraycopy(new Object[2], 0);

    try {
      arraycopy(new Object[1], 1);
      throw new Error("Should not be here");
    } catch (ArrayIndexOutOfBoundsException aiooe) {
      // Ignore.
    }
  }

  /// CHECK-START-X86_64: void Main.arraycopy() disassembly (after)
  /// CHECK:          InvokeStaticOrDirect intrinsic:SystemArrayCopy
  /// CHECK-NOT:      test {{^[^\[].*}}, {{^[^\[].*}}
  /// CHECK-NOT:      call
  /// CHECK:          ReturnVoid
  // Checks that the call is intrinsified and that there is no register test instruction
  // when we know the source and destination are not null.
  public static void arraycopy() {
    Object[] obj = new Object[4];
    System.arraycopy(obj, 1, obj, 0, 1);
  }

  public static void arraycopy(Object obj) {
    System.arraycopy(obj, 1, obj, 0, 1);
  }

  // Test case for having enough registers on x86 for the arraycopy intrinsic.
  /// CHECK-START-X86: void Main.arraycopy(java.lang.Object[], int) disassembly (after)
  /// CHECK:          InvokeStaticOrDirect intrinsic:SystemArrayCopy
  /// CHECK-NOT:      mov {{[a-z]+}}, [esp + {{[0-9]+}}]
  /// CHECK:          ReturnVoid
  public static void arraycopy(Object[] obj, int pos) {
    System.arraycopy(obj, pos, obj, 0, obj.length);
  }

  // Test case for having enough registers on x86 for the arraycopy intrinsic
  // when an input is passed twice.
  /// CHECK-START-X86: int Main.arraycopy2(java.lang.Object[], int) disassembly (after)
  /// CHECK:          InvokeStaticOrDirect intrinsic:SystemArrayCopy
  /// CHECK-NOT:      mov {{[a-z]+}}, [esp + {{[0-9]+}}]
  /// CHECK:          Return
  public static int arraycopy2(Object[] obj, int pos) {
    System.arraycopy(obj, pos, obj, pos - 1, obj.length);
    return pos;
  }

  // Test case for not having enough registers on x86. The arraycopy intrinsic
  // will ask for length to be in stack and load it.
  /// CHECK-START-X86: int Main.arraycopy3(java.lang.Object[], java.lang.Object[], int, int, int) disassembly (after)
  /// CHECK:          InvokeStaticOrDirect intrinsic:SystemArrayCopy
  /// CHECK:          mov {{[a-z]+}}, [esp + {{[0-9]+}}]
  /// CHECK:          Return
  public static int arraycopy3(Object[] obj1, Object[] obj2, int input1, int input3, int input4) {
    System.arraycopy(obj1, input1, obj2, input3, input4);
    System.out.println(obj1);
    System.out.println(obj2);
    return input1 + input3 + input4;
  }

  // Test case for Char specialization when destination array is non-null.
  //
  /// CHECK-START-RISCV64: void Main.arraycopyCharDstNonNull() disassembly (after)
  /// CHECK:          InvokeStaticOrDirect intrinsic:SystemArrayCopyChar
  /// CHECK-NEXT:     beqz
  /// CHECK-NOT:      beqz
  /// CHECK:          ReturnVoid
  //
  /// CHECK-START-ARM64: void Main.arraycopyCharDstNonNull() disassembly (after)
  /// CHECK:          InvokeStaticOrDirect intrinsic:SystemArrayCopyChar
  /// CHECK-NEXT:     cbz {{\w+}},
  /// CHECK-NOT:      cbz {{\w+}},
  /// CHECK:          ReturnVoid
  //
  /// CHECK-START-ARM: void Main.arraycopyCharDstNonNull() disassembly (after)
  /// CHECK:          InvokeStaticOrDirect intrinsic:SystemArrayCopyChar
  /// CHECK-NEXT:     cmp {{\w+}}, #0
  /// CHECK-NEXT:     beq{{\.w?}}
  /// CHECK-NOT:      cmp {{\w+}}, #0
  /// CHECK:          ReturnVoid
  //
  /// CHECK-START-{X86,X86_64}: void Main.arraycopyCharDstNonNull() disassembly (after)
  /// CHECK:          InvokeStaticOrDirect intrinsic:SystemArrayCopyChar
  /// CHECK-NEXT:     test <<reg1:\w+>>, <<reg1>>
  /// CHECK-NEXT:     jz/eq
  /// CHECK-NOT:      test {{\w+}}, {{\w+}}
  /// CHECK:          ReturnVoid
  public void arraycopyCharDstNonNull() {
    char[] arrChar2 = new char[1];
    System.arraycopy(arrChar, 0, arrChar2, 0, 1);
  }

  // Test case for Char specialization when source and destination arrays are the same.
  //
  /// CHECK-START-RISCV64: void Main.arraycopyCharSameSrcDstForward() disassembly (after)
  /// CHECK:          InvokeStaticOrDirect intrinsic:SystemArrayCopyChar
  /// CHECK-NEXT:     auipc a0, {{\d+}}
  /// CHECK-NEXT:     {{lwu|ld}} a0, {{\d+}}(a0)
  /// CHECK-NEXT:     ld ra, {{\d+}}(a0)
  /// CHECK-NEXT:     c.jalr ra
  /// CHECK:          ReturnVoid
  //
  /// CHECK-START-ARM64: void Main.arraycopyCharSameSrcDstForward() disassembly (after)
  /// CHECK:          InvokeStaticOrDirect intrinsic:SystemArrayCopyChar
  /// CHECK-NEXT:     adrp
  /// CHECK-NEXT:     ldr
  /// CHECK-NEXT:     ldr lr,
  /// CHECK-NEXT:     blr lr
  /// CHECK:          ReturnVoid
  //
  /// CHECK-START-ARM: void Main.arraycopyCharSameSrcDstForward() disassembly (after)
  /// CHECK:          InvokeStaticOrDirect intrinsic:SystemArrayCopyChar
  /// CHECK:          add <<reg:\w+>>, pc
  /// CHECK-NEXT:     ldr <<reg>>, [<<reg>>]
  /// CHECK-NEXT:     ldr lr, [<<reg>>, #{{\d+}}]
  /// CHECK-NEXT:     blx lr
  /// CHECK:          ReturnVoid
  //
  /// CHECK-START-{X86,X86_64}: void Main.arraycopyCharSameSrcDstForward() disassembly (after)
  /// CHECK:          InvokeStaticOrDirect intrinsic:SystemArrayCopyChar
  /// CHECK-NEXT:     mov{{q?}} {{\w+}}, [{{RIP|ebp}} + {{\w+}}]
  /// CHECK-NEXT:     call [{{\w+}} + {{\d+}}]
  /// CHECK:          ReturnVoid
  public void arraycopyCharSameSrcDstForward() {
    // overlapping arrays, source position < destination position => not intrinsified (may clobber)
    System.arraycopy(arrChar, 0, arrChar, 1, 1);
  }

  // Test case for Char specialization when source and destination arrays are the same.
  //
  /// CHECK-START-RISCV64: void Main.arraycopyCharSameSrcDstBackward() disassembly (after)
  /// CHECK:          InvokeStaticOrDirect intrinsic:SystemArrayCopyChar
  /// CHECK-NEXT:     beqz
  /// CHECK-NOT:      beqz
  /// CHECK:          ReturnVoid
  //
  /// CHECK-START-ARM64: void Main.arraycopyCharSameSrcDstBackward() disassembly (after)
  /// CHECK:          InvokeStaticOrDirect intrinsic:SystemArrayCopyChar
  /// CHECK-NEXT:     cbz {{\w+}},
  /// CHECK-NOT:      cbz {{\w+}},
  /// CHECK:          ReturnVoid
  //
  /// CHECK-START-ARM: void Main.arraycopyCharSameSrcDstBackward() disassembly (after)
  /// CHECK:          InvokeStaticOrDirect intrinsic:SystemArrayCopyChar
  /// CHECK-NEXT:     cmp {{\w+}}, #0
  /// CHECK-NEXT:     beq{{\.w?}}
  /// CHECK-NOT:      cmp {{\w+}}, #0
  /// CHECK:          ReturnVoid
  //
  /// CHECK-START-{X86,X86_64}: void Main.arraycopyCharSameSrcDstBackward() disassembly (after)
  /// CHECK:          InvokeStaticOrDirect intrinsic:SystemArrayCopyChar
  /// CHECK-NEXT:     test <<reg1:\w+>>, <<reg1>>
  /// CHECK-NEXT:     jz/eq
  /// CHECK-NOT:      test {{\w+}}, {{\w+}}
  /// CHECK:          ReturnVoid
  public void arraycopyCharSameSrcDstBackward() {
    // overlapping arrays, source position > destination position => intrinsified (no clobber)
    System.arraycopy(arrChar, 1, arrChar, 0, 1);
  }

  // Test case for Byte specialization when destination array is non-null.
  //
  /// CHECK-START-RISCV64: void Main.arraycopyByteDstNonNull() disassembly (after)
  /// CHECK:          InvokeStaticOrDirect intrinsic:SystemArrayCopyByte
  /// CHECK-NEXT:     beqz
  /// CHECK-NOT:      beqz
  /// CHECK:          ReturnVoid
  //
  /// CHECK-START-ARM64: void Main.arraycopyByteDstNonNull() disassembly (after)
  /// CHECK:          InvokeStaticOrDirect intrinsic:SystemArrayCopyByte
  /// CHECK-NEXT:     cbz {{\w+}},
  /// CHECK-NOT:      cbz {{\w+}},
  /// CHECK:          ReturnVoid
  //
  /// CHECK-START-ARM: void Main.arraycopyByteDstNonNull() disassembly (after)
  /// CHECK:          InvokeStaticOrDirect intrinsic:SystemArrayCopyByte
  /// CHECK-NEXT:     cmp {{\w+}}, #0
  /// CHECK-NEXT:     beq{{\.w?}}
  /// CHECK-NOT:      cmp {{\w+}}, #0
  /// CHECK:          ReturnVoid
  //
  /// CHECK-START-{X86,X86_64}: void Main.arraycopyByteDstNonNull() disassembly (after)
  /// CHECK:          InvokeStaticOrDirect intrinsic:SystemArrayCopyByte
  /// CHECK-NEXT:     test <<reg1:\w+>>, <<reg1>>
  /// CHECK-NEXT:     jz/eq
  /// CHECK-NOT:      test {{\w+}}, {{\w+}}
  /// CHECK:          ReturnVoid
  public void arraycopyByteDstNonNull() {
    byte[] arrByte2 = new byte[1];
    System.arraycopy(arrByte, 0, arrByte2, 0, 1);
  }

  // Test case for Byte specialization when source and destination arrays are the same.
  /// CHECK-START-RISCV64: void Main.arraycopyByteSameSrcDstForward() disassembly (after)
  /// CHECK:          InvokeStaticOrDirect intrinsic:SystemArrayCopyByte
  /// CHECK-NEXT:     auipc a0, {{\d+}}
  /// CHECK-NEXT:     {{lwu|ld}} a0, {{\d+}}(a0)
  /// CHECK-NEXT:     ld ra, {{\d+}}(a0)
  /// CHECK-NEXT:     c.jalr ra
  /// CHECK:          ReturnVoid
  //
  /// CHECK-START-ARM64: void Main.arraycopyByteSameSrcDstForward() disassembly (after)
  /// CHECK:          InvokeStaticOrDirect intrinsic:SystemArrayCopyByte
  /// CHECK-NEXT:     adrp
  /// CHECK-NEXT:     ldr
  /// CHECK-NEXT:     ldr lr,
  /// CHECK-NEXT:     blr lr
  /// CHECK:          ReturnVoid
  //
  /// CHECK-START-ARM: void Main.arraycopyByteSameSrcDstForward() disassembly (after)
  /// CHECK:          InvokeStaticOrDirect intrinsic:SystemArrayCopyByte
  /// CHECK:          add <<reg:\w+>>, pc
  /// CHECK-NEXT:     ldr <<reg>>, [<<reg>>]
  /// CHECK-NEXT:     ldr lr, [<<reg>>, #{{\d+}}]
  /// CHECK-NEXT:     blx lr
  /// CHECK:          ReturnVoid
  //
  /// CHECK-START-{X86,X86_64}: void Main.arraycopyByteSameSrcDstForward() disassembly (after)
  /// CHECK:          InvokeStaticOrDirect intrinsic:SystemArrayCopyByte
  /// CHECK-NEXT:     mov{{q?}} {{\w+}}, [{{RIP|ebp}} + {{\w+}}]
  /// CHECK-NEXT:     call [{{\w+}} + {{\d+}}]
  /// CHECK:          ReturnVoid
  public void arraycopyByteSameSrcDstForward() {
    // overlapping arrays, source position < destination position => not intrinsified (may clobber)
    System.arraycopy(arrByte, 0, arrByte, 1, 1);
  }

  // Test case for Byte specialization when source and destination arrays are the same.
  /// CHECK-START-RISCV64: void Main.arraycopyByteSameSrcDstBackward() disassembly (after)
  /// CHECK:          InvokeStaticOrDirect intrinsic:SystemArrayCopyByte
  /// CHECK-NEXT:     beqz
  /// CHECK-NOT:      beqz
  /// CHECK:          ReturnVoid
  //
  /// CHECK-START-ARM64: void Main.arraycopyByteSameSrcDstBackward() disassembly (after)
  /// CHECK:          InvokeStaticOrDirect intrinsic:SystemArrayCopyByte
  /// CHECK-NEXT:     cbz {{\w+}},
  /// CHECK-NOT:      cbz {{\w+}},
  /// CHECK:          ReturnVoid
  //
  /// CHECK-START-ARM: void Main.arraycopyByteSameSrcDstBackward() disassembly (after)
  /// CHECK:          InvokeStaticOrDirect intrinsic:SystemArrayCopyByte
  /// CHECK-NEXT:     cmp {{\w+}}, #0
  /// CHECK-NEXT:     beq{{\.w?}}
  /// CHECK-NOT:      cmp {{\w+}}, #0
  /// CHECK:          ReturnVoid
  //
  /// CHECK-START-{X86,X86_64}: void Main.arraycopyByteSameSrcDstBackward() disassembly (after)
  /// CHECK:          InvokeStaticOrDirect intrinsic:SystemArrayCopyByte
  /// CHECK-NEXT:     test <<reg1:\w+>>, <<reg1>>
  /// CHECK-NEXT:     jz/eq
  /// CHECK-NOT:      test {{\w+}}, {{\w+}}
  /// CHECK:          ReturnVoid
  public void arraycopyByteSameSrcDstBackward() {
    // overlapping arrays, source position > destination position => intrinsified (no clobber)
    System.arraycopy(arrByte, 1, arrByte, 0, 1);
  }
  // Test case for Int specialization when destination array is non-null.
  //
  /// CHECK-START-RISCV64: void Main.arraycopyIntDstNonNull() disassembly (after)
  /// CHECK:          InvokeStaticOrDirect intrinsic:SystemArrayCopyInt
  /// CHECK-NEXT:     beqz
  /// CHECK-NOT:      beqz
  /// CHECK:          ReturnVoid
  //
  /// CHECK-START-ARM64: void Main.arraycopyIntDstNonNull() disassembly (after)
  /// CHECK:          InvokeStaticOrDirect intrinsic:SystemArrayCopyInt
  /// CHECK-NEXT:     cbz {{\w+}},
  /// CHECK-NOT:      cbz {{\w+}},
  /// CHECK:          ReturnVoid
  //
  /// CHECK-START-ARM: void Main.arraycopyIntDstNonNull() disassembly (after)
  /// CHECK:          InvokeStaticOrDirect intrinsic:SystemArrayCopyInt
  /// CHECK-NEXT:     cmp {{\w+}}, #0
  /// CHECK-NEXT:     beq{{\.w?}}
  /// CHECK-NOT:      cmp {{\w+}}, #0
  /// CHECK:          ReturnVoid
  //
  /// CHECK-START-{X86,X86_64}: void Main.arraycopyIntDstNonNull() disassembly (after)
  /// CHECK:          InvokeStaticOrDirect intrinsic:SystemArrayCopyInt
  /// CHECK-NEXT:     test <<reg1:\w+>>, <<reg1>>
  /// CHECK-NEXT:     jz/eq
  /// CHECK-NOT:      test {{\w+}}, {{\w+}}
  /// CHECK:          ReturnVoid
  public void arraycopyIntDstNonNull() {
    int[] arrInt2 = new int[1];
    System.arraycopy(arrInt, 0, arrInt2, 0, 1);
  }

  // Test case for Int specialization when source and destination arrays are the same.
  /// CHECK-START-RISCV64: void Main.arraycopyIntSameSrcDstForward() disassembly (after)
  /// CHECK:          InvokeStaticOrDirect intrinsic:SystemArrayCopyInt
  /// CHECK-NEXT:     auipc a0, {{\d+}}
  /// CHECK-NEXT:     {{lwu|ld}} a0, {{\d+}}(a0)
  /// CHECK-NEXT:     ld ra, {{\d+}}(a0)
  /// CHECK-NEXT:     c.jalr ra
  /// CHECK:          ReturnVoid
  //
  /// CHECK-START-ARM64: void Main.arraycopyIntSameSrcDstForward() disassembly (after)
  /// CHECK:          InvokeStaticOrDirect intrinsic:SystemArrayCopyInt
  /// CHECK-NEXT:     adrp
  /// CHECK-NEXT:     ldr
  /// CHECK-NEXT:     ldr lr,
  /// CHECK-NEXT:     blr lr
  /// CHECK:          ReturnVoid
  //
  /// CHECK-START-ARM: void Main.arraycopyIntSameSrcDstForward() disassembly (after)
  /// CHECK:          InvokeStaticOrDirect intrinsic:SystemArrayCopyInt
  /// CHECK:          add <<reg:\w+>>, pc
  /// CHECK-NEXT:     ldr <<reg>>, [<<reg>>]
  /// CHECK-NEXT:     ldr lr, [<<reg>>, #{{\d+}}]
  /// CHECK-NEXT:     blx lr
  /// CHECK:          ReturnVoid
  //
  /// CHECK-START-{X86,X86_64}: void Main.arraycopyIntSameSrcDstForward() disassembly (after)
  /// CHECK:          InvokeStaticOrDirect intrinsic:SystemArrayCopyInt
  /// CHECK-NEXT:     mov{{q?}} {{\w+}}, [{{RIP|ebp}} + {{\w+}}]
  /// CHECK-NEXT:     call [{{\w+}} + {{\d+}}]
  /// CHECK:          ReturnVoid
  public void arraycopyIntSameSrcDstForward() {
    // overlapping arrays, source position < destination position => not intrinsified (may clobber)
    System.arraycopy(arrInt, 0, arrInt, 1, 1);
  }

  // Test case for Int specialization when source and destination arrays are the same.
  /// CHECK-START-RISCV64: void Main.arraycopyIntSameSrcDstBackward() disassembly (after)
  /// CHECK:          InvokeStaticOrDirect intrinsic:SystemArrayCopyInt
  /// CHECK-NEXT:     beqz
  /// CHECK-NOT:      beqz
  /// CHECK:          ReturnVoid
  //
  /// CHECK-START-ARM64: void Main.arraycopyIntSameSrcDstBackward() disassembly (after)
  /// CHECK:          InvokeStaticOrDirect intrinsic:SystemArrayCopyInt
  /// CHECK-NEXT:     cbz {{\w+}},
  /// CHECK-NOT:      cbz {{\w+}},
  /// CHECK:          ReturnVoid
  //
  /// CHECK-START-ARM: void Main.arraycopyIntSameSrcDstBackward() disassembly (after)
  /// CHECK:          InvokeStaticOrDirect intrinsic:SystemArrayCopyInt
  /// CHECK-NEXT:     cmp {{\w+}}, #0
  /// CHECK-NEXT:     beq{{\.w?}}
  /// CHECK-NOT:      cmp {{\w+}}, #0
  /// CHECK:          ReturnVoid
  //
  /// CHECK-START-{X86,X86_64}: void Main.arraycopyIntSameSrcDstBackward() disassembly (after)
  /// CHECK:          InvokeStaticOrDirect intrinsic:SystemArrayCopyInt
  /// CHECK-NEXT:     test <<reg1:\w+>>, <<reg1>>
  /// CHECK-NEXT:     jz/eq
  /// CHECK-NOT:      test {{\w+}}, {{\w+}}
  /// CHECK:          ReturnVoid
  public void arraycopyIntSameSrcDstBackward() {
    // overlapping arrays, source position > destination position => intrinsified (no clobber)
    System.arraycopy(arrInt, 1, arrInt, 0, 1);
  }

  // Test case for Float specialization (which is not an intrinsic).
  //
  /// CHECK-START: void Main.arraycopyFloat() instruction_simplifier (after)
  /// CHECK:      InvokeStaticOrDirect method_name:java.lang.System.arraycopy intrinsic:None
  //
  /// CHECK-START: void Main.arraycopyFloat() disassembly (after)
  /// CHECK:      InvokeStaticOrDirect intrinsic:None
  /// CHECK-NOT:  IntrinsicSlowPath
  public void arraycopyFloat() {
    float[] arrFloat2 = new float[1];
    System.arraycopy(arrFloat, 0, arrFloat2, 0, 1);
  }

  // Test case to verify shared slow path optimization happens for specialized float arraycopies.
  // We need at least 2 calls to trigger the shared slow path.
  //
  /// CHECK-START: void Main.twoFloatArraycopies() prepare_for_register_allocation (after)
  /// CHECK:      InvokeStaticOrDirect method_name:java.lang.System.arraycopy intrinsic:None shared_slow_path:true
  /// CHECK:      InvokeStaticOrDirect method_name:java.lang.System.arraycopy intrinsic:None shared_slow_path:true
  //
  /// CHECK-START-X86_64: void Main.twoFloatArraycopies() disassembly (after)
  /// CHECK:      InvokeStaticOrDirect method_name:java.lang.System.arraycopy intrinsic:None shared_slow_path:true
  /// CHECK:      InvokeStaticOrDirect method_name:java.lang.System.arraycopy intrinsic:None shared_slow_path:true
  /// CHECK:      SharedInvokeBssStaticOrDirectSlowPathX86_64
  /// CHECK-NOT:  SharedInvokeBssStaticOrDirectSlowPathX86_64
  //
  /// CHECK-START-ARM64: void Main.twoFloatArraycopies() disassembly (after)
  /// CHECK:      InvokeStaticOrDirect method_name:java.lang.System.arraycopy intrinsic:None shared_slow_path:true
  /// CHECK:      InvokeStaticOrDirect method_name:java.lang.System.arraycopy intrinsic:None shared_slow_path:true
  /// CHECK:      SharedInvokeBssStaticOrDirectSlowPathARM64
  /// CHECK-NOT:  SharedInvokeBssStaticOrDirectSlowPathARM64
  //
  /// CHECK-START-ARM: void Main.twoFloatArraycopies() disassembly (after)
  /// CHECK:      InvokeStaticOrDirect method_name:java.lang.System.arraycopy intrinsic:None shared_slow_path:true
  /// CHECK:      InvokeStaticOrDirect method_name:java.lang.System.arraycopy intrinsic:None shared_slow_path:true
  /// CHECK:      SharedInvokeBssStaticOrDirectSlowPathARMVIXL
  /// CHECK-NOT:  SharedInvokeBssStaticOrDirectSlowPathARMVIXL
  //
  /// CHECK-START-RISCV64: void Main.twoFloatArraycopies() disassembly (after)
  /// CHECK:      InvokeStaticOrDirect method_name:java.lang.System.arraycopy intrinsic:None shared_slow_path:true
  /// CHECK:      InvokeStaticOrDirect method_name:java.lang.System.arraycopy intrinsic:None shared_slow_path:true
  /// CHECK:      SharedInvokeBssStaticOrDirectSlowPathRISCV64
  /// CHECK-NOT:  SharedInvokeBssStaticOrDirectSlowPathRISCV64
  public void twoFloatArraycopies() {
    float[] arrFloat2 = new float[1];
    System.arraycopy(arrFloat, 0, arrFloat2, 0, 1);
    System.arraycopy(arrFloat, 0, arrFloat2, 0, 1);
  }
}
