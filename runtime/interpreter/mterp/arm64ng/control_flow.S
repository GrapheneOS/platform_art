%def bincmp(condition=""):
    /*
     * Generic two-operand compare-and-branch operation.  Provide a "condition"
     * fragment that specifies the comparison to perform.
     *
     * For: if-eq, if-ne, if-lt, if-ge, if-gt, if-le
     */
    /* if-cmp vA, vB, +CCCC */
    lsr     w3, wINST, #12              // w3<- B
    ubfx    w2, wINST, #8, #4           // w2<- A
    GET_VREG w1, w3                     // w1<- vB
    GET_VREG w0, w2                     // w0<- vA
    cmp     w0, w1                      // compare (vA, vB)
#ifdef VALUE_CLASSES_ARE_ENABLED
%   slow_path = ""
%   target_label = ".L{}_branch_taken".format(opcode)
%   if condition == "eq":
%     slow_path = add_slow_path_for_last_prefix(bincmp_slow_path, condition)
%     target_label = ".L{}_equal".format(slow_path)
%   elif condition == "ne":
%     slow_path = add_slow_path_for_last_prefix(bincmp_slow_path, condition)
%     target_label = slow_path
%   pass
    b.${condition} ${target_label}
%   if condition == "eq":
      // Do the comparisons with null and value class check in the main handler.
      // Go to the slow path only for an actual value object on left hand side.
      // Check only one vreg for being a reference, the other is implied.
      GET_VREG_OBJECT w1, w3            // w1<- refs[B]
      cbz w0, 1f
      cbz w1, 1f
      ldr w2, [x0, #MIRROR_OBJECT_CLASS_OFFSET]
      UNPOISON_HEAP_REF w2
      ldr w3, [x2, #MIRROR_CLASS_FLAGS_OFFSET]
      tst w3, #CLASS_FLAGS_CLASS_IS_VALUE
      b.ne ${slow_path}
1:
#ifdef USE_HEAP_POISONING
%     slow_path_not_equal = ".L{}_not_equal".format(slow_path)
      b ${slow_path_not_equal}          // Dispatch would not fit in 64B.
#else
%     bincmp_dispatch(taken=False)
#endif // USE_HEAP_POISONING
%     pass
%   else:
%     bincmp_dispatch(taken=False)
%   if condition != "eq" and condition != "ne":
${target_label}:
%     bincmp_dispatch(taken=True)
%   pass
#else
    b.${condition} 1f
%   bincmp_dispatch(taken=False)
1:
%   bincmp_dispatch(taken=True)
#endif // VALUE_CLASSES_ARE_ENABLED
%   pass

%def bincmp_dispatch(taken):
%   if taken:
      FETCH_S wINST, 1                  // wINST<- branch offset, in code units
      BRANCH
%   else:
      FETCH_ADVANCE_INST 2
      PREPARE_OPCODE_DISPATCH           // insert opcode to xIBASE
      GOTO_OPCODE                       // jump to next instruction
%   pass

%def bincmp_slow_path(condition):
#ifdef VALUE_CLASSES_ARE_ENABLED
%   if condition == "ne":
      // Check only one vreg for being a reference, the other is implied.
      GET_VREG_OBJECT w1, w3            // w1<- refs[B]
      cbz w0, .L${opcode}_slow_path_not_equal
      cbz w1, .L${opcode}_slow_path_not_equal
      ldr w2, [x0, #MIRROR_OBJECT_CLASS_OFFSET]
      UNPOISON_HEAP_REF w2
      ldr w3, [x2, #MIRROR_CLASS_FLAGS_OFFSET]
      tbz w3, #CLASS_FLAGS_CLASS_IS_VALUE_BIT, .L${opcode}_slow_path_not_equal
    // else these checks were done in the main handler.
    ldr w4, [x1, #MIRROR_OBJECT_CLASS_OFFSET]
    UNPOISON_HEAP_REF w4
    TEST_IF_MARKING .L${opcode}_read_barrier
    cmp w2, w4
    bne .L${opcode}_slow_path_not_equal
.L${opcode}_slow_path_compare_value_object:
    // Compare the contents of the two objects, including any padding for `kObjectAlignment`.
    // TODO: Update this when implementing the reduced 32-bit header, b/484909677 .
#if MIRROR_OBJECT_HEADER_SIZE != 8 || OBJECT_ALIGNMENT != 8
#error "Unexpected object header size and/or alignment."
#endif
    ldr w4, [x2, #MIRROR_CLASS_OBJECT_SIZE_OFFSET]  // w4<- object size
    mov w5, #MIRROR_OBJECT_HEADER_SIZE  // w5<- start offset for comparison
    cmp w4, #MIRROR_OBJECT_HEADER_SIZE
    b.eq .L${opcode}_slow_path_equal    // Skip the comparison if the value class has no fields.
.L${opcode}_slow_path_cmp_loop:
    ldr x6, [x0, x5]
    ldr x7, [x1, x5]
    add x5, x5, #8
    cmp x6, x7
    b.ne .L${opcode}_slow_path_content_differs
    cmp x5, x4
    b.lo .L${opcode}_slow_path_cmp_loop
.L${opcode}_slow_path_equal:
%   bincmp_dispatch(condition == "eq")
.L${opcode}_slow_path_content_differs:
    // If there are no references, different content means the value objects are not equal.
    tbz x3, #CLASS_FLAG_NO_REFERENCE_FIELDS_BIT, .L${opcode}_slow_path_runtime_check
.L${opcode}_slow_path_not_equal:
%   bincmp_dispatch(condition == "ne")
.L${opcode}_slow_path_runtime_check:
    CALL_SYMBOL art_quick_compare_value_objects
    cbnz w0, .L${opcode}_slow_path_equal
    b .L${opcode}_slow_path_not_equal
.L${opcode}_read_barrier:
    CALL_SYMBOL art_quick_read_barrier_mark_reg02
    CALL_SYMBOL art_quick_read_barrier_mark_reg04
    cmp w2, w4
    b.ne .L${opcode}_slow_path_not_equal
    b .L${opcode}_slow_path_compare_value_object
#else
    udf #0
#endif // VALUE_CLASSES_ARE_ENABLED
%   pass

%def zcmp(compare=False, branch=""):
    /*
     * Generic one-operand compare-and-branch operation.  Provide a "condition"
     * fragment that specifies the comparison to perform.
     *
     * for: if-eqz, if-nez, if-ltz, if-gez, if-gtz, if-lez
     */
    /* if-cmp vAA, +BBBB */
    lsr     w0, wINST, #8               // w0<- AA
    GET_VREG w2, w0                     // w2<- vAA
%   if compare:
      cmp     w2, #0                    // compare (vA, 0)
    ${branch} 1f
    FETCH_ADVANCE_INST 2
    PREPARE_OPCODE_DISPATCH             // insert opcode to xIBASE
    GOTO_OPCODE                         // jump to next instruction
1:
    FETCH_S wINST, 1                    // w1<- branch offset, in code units
    BRANCH

%def op_goto():
/*
 * Unconditional branch, 8-bit offset.
 *
 * The branch distance is a signed code-unit offset, which we need to
 * double to get a byte offset.
 */
    /* goto +AA */
    sbfx    wINST, wINST, #8, #8           // wINST<- ssssssAA (sign-extended)
    BRANCH

%def op_goto_16():
/*
 * Unconditional branch, 16-bit offset.
 *
 * The branch distance is a signed code-unit offset, which we need to
 * double to get a byte offset.
 */
    /* goto/16 +AAAA */
    FETCH_S wINST, 1                    // wINST<- ssssAAAA (sign-extended)
    BRANCH

%def op_goto_32():
/*
 * Unconditional branch, 32-bit offset.
 *
 * The branch distance is a signed code-unit offset, which we need to
 * double to get a byte offset.
 *
 * Because we need the SF bit set, we'll use an adds
 * to convert from Dalvik offset to byte offset.
 */
    /* goto/32 +AAAAAAAA */
    FETCH w0, 1                         // w0<- aaaa (lo)
    FETCH w1, 2                         // w1<- AAAA (hi)
    orr     wINST, w0, w1, lsl #16      // wINST<- AAAAaaaa
    BRANCH

%def op_if_eq():
%  bincmp(condition="eq")

%def op_if_eqz():
%  zcmp(branch="cbz     w2,")

%def op_if_ge():
%  bincmp(condition="ge")

%def op_if_gez():
%  zcmp(branch="tbz     w2, #31,")

%def op_if_gt():
%  bincmp(condition="gt")

%def op_if_gtz():
%  zcmp(compare=True, branch="b.gt")

%def op_if_le():
%  bincmp(condition="le")

%def op_if_lez():
%  zcmp(compare=True, branch="b.le")

%def op_if_lt():
%  bincmp(condition="lt")

%def op_if_ltz():
%  zcmp(branch="tbnz    w2, #31,")

%def op_if_ne():
%  bincmp(condition="ne")

%def op_if_nez():
%  zcmp(branch="cbnz    w2,")

%def op_packed_switch(func="NterpDoPackedSwitch"):
/*
 * Handle a packed-switch or sparse-switch instruction.  In both cases
 * we decode it and hand it off to a helper function.
 *
 * We don't really expect backward branches in a switch statement, but
 * they're perfectly legal, so we check for them here.
 *
 * for: packed-switch, sparse-switch
 */
    /* op vAA, +BBBB */
    FETCH   w0, 1                       // x0<- 000000000000bbbb (lo)
    FETCH_S x1, 2                       // x1<- ssssssssssssBBBB (hi)
    lsr     w3, wINST, #8               // w3<- AA
    orr     x0, x0, x1, lsl #16         // x0<- ssssssssBBBBbbbb
    GET_VREG w1, w3                     // w1<- vAA
    add     x0, xPC, x0, lsl #1         // x0<- PC + ssssssssBBBBbbbb*2
    CALL_SYMBOL $func                   // w0<- code-unit branch offset
    sxtw    xINST, w0
    BRANCH

%def op_sparse_switch():
%  op_packed_switch(func="NterpDoSparseSwitch")

/*
 * Return a 32-bit value.
 */
%def op_return(is_object=False, is_void=False, is_wide=False):
%   if is_void:
      // Thread fence for constructor
      dmb ishst
%   else:
      lsr     w2, wINST, #8               // w2<- AA
%     if is_wide:
        GET_VREG_WIDE x0, w2                // x0<- vAA
        // In case we're going back to compiled code, put the
        // result also in d0
        fmov d0, x0
%     else:
        GET_VREG w0, w2                     // r0<- vAA
%       if is_object:
.L${opcode}_restore_registers_and_return:  // `return-wide` handler jumps here to shorten the code.
%         pass
%       else:
          // In case we're going back to compiled code, put the
          // result also in s0.
          fmov s0, w0
%   if is_wide:
      // To fit the handler in the 64B, jump to the code in `return-object`.
%     return_object_opcode = re.sub("return_wide", "return_object", opcode);
      b .L${return_object_opcode}_restore_registers_and_return
%   else:
      .cfi_remember_state
      ldr ip, [xREFS, #-8]
      mov sp, ip
      .cfi_def_cfa sp, CALLEE_SAVES_SIZE
      RESTORE_ALL_CALLEE_SAVES
      ret
      .cfi_restore_state
      CFI_DEF_CFA_BREG_PLUS_UCONST CFI_REFS, -8, CALLEE_SAVES_SIZE

%def op_return_object():
%  op_return(is_object=True)

%def op_return_void():
%  op_return(is_void=True)

%def op_return_wide():
%  op_return(is_wide=True)

%def op_throw():
  EXPORT_PC
  lsr      w2, wINST, #8               // r2<- AA
  GET_VREG w0, w2                      // r0<- vAA (exception object)
  mov x1, xSELF
  CALL_SYMBOL art_quick_deliver_exception
  brk 0
