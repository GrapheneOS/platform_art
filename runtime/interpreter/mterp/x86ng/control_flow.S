%def bincmp(revcmp=""):
/*
 * Generic two-operand compare-and-branch operation.  Provide a "revcmp"
 * fragment that specifies the *reverse* comparison to perform, e.g.
 * for "if-le" you would use "gt".
 *
 * For: if-eq, if-ne, if-lt, if-ge, if-gt, if-le
 */
    /* if-cmp vA, vB, +CCCC */
    movl    rINST, %ecx                     # ecx <- A+
    sarl    $$4, rINST                      # rINST <- B
    andb    $$0xf, %cl                      # ecx <- A
    GET_VREG %eax, %ecx                     # eax <- vA
    cmpl    VREG_ADDRESS(rINST), %eax       # compare (vA, vB)
#ifdef VALUE_CLASSES_ARE_ENABLED
//  Here and in `bincmp_slow_path`:
//    * `eax` stores vA, `ecx` - vA.getClass()
//    * `ebx` stores vB, `edx` - vB.getClass()
%   slow_path = ""
%   if revcmp == "ne" or revcmp == "e":
%     slow_path = add_slow_path(bincmp_slow_path, revcmp)
%   pass
%   if revcmp == "ne":
      je 1f
      // References are different. If either is null, then vA != vB.
      cmpl $$0, VREG_REF_ADDRESS(%ecx)
      je 2f
      cmpl $$0, VREG_REF_ADDRESS(rINST)
      je 2f
      movl VREG_REF_ADDRESS(%ecx), %eax
      movl MIRROR_OBJECT_CLASS_OFFSET(%eax), %ecx
      UNPOISON_HEAP_REF ecx
      testl LITERAL(CLASS_FLAGS_CLASS_IS_VALUE), MIRROR_CLASS_FLAGS_OFFSET(%ecx)
      jnz ${slow_path}
      jmp 2f
%   elif revcmp == "e":
      je 2f // If references are equal, then vA != vB is false.
      cmpl $$0, VREG_REF_ADDRESS(%ecx)
      je 1f
      cmpl $$0, VREG_REF_ADDRESS(rINST)
      je 1f
      movl VREG_REF_ADDRESS(%ecx), %eax
      movl MIRROR_OBJECT_CLASS_OFFSET(%eax), %ecx
      UNPOISON_HEAP_REF ecx
      testl LITERAL(CLASS_FLAGS_CLASS_IS_VALUE), MIRROR_CLASS_FLAGS_OFFSET(%ecx)
      jnz ${slow_path}
%   else:
      j${revcmp}   2f
%   pass
#else
    j${revcmp}   2f
#endif // VALUE_CLASSES_ARE_ENABLED
1:
%   bincmp_dispatch(True)
2:
%   bincmp_dispatch(False)

%def bincmp_dispatch(taken):
%   if taken:
      movswl 2(rPC), rINST                  # Get signed branch offset
      BRANCH
%   else:
      ADVANCE_PC_FETCH_AND_GOTO_NEXT 2
%   pass

%def bincmp_slow_path(revcmp):
#ifdef VALUE_CLASSES_ARE_ENABLED
    pushl %ebx                              # Save EBX/rINST
    pushl %edx                              # Save EDX/rIBASE
    movl VREG_REF_ADDRESS(rINST), %ebx
    movl MIRROR_OBJECT_CLASS_OFFSET(%ebx), %edx
    UNPOISON_HEAP_REF edx
    cmpl $$0, rSELF:THREAD_READ_BARRIER_MARK_REG00_OFFSET
    jne .L${opcode}_read_barrier
    cmpl %edx, %ecx
    jne .L${opcode}_slow_path_not_equal
.L${opcode}_slow_path_compare_value_object:
    // Compare the contents of the two objects, including any padding for `kObjectAlignment`.
    // TODO: Update this when implementing the reduced 32-bit header, b/484909677 .
#if MIRROR_OBJECT_HEADER_SIZE != 8 || OBJECT_ALIGNMENT != 8
#error "Unexpected object header size and/or alignment."
#endif
    // `repe cmpsw` will clobber ESI/EDI. Instead, using already saved EDX as a counter.
    movl MIRROR_CLASS_OBJECT_SIZE_OFFSET(%ecx), %edx
    decl %edx
    shrl $$3, %edx
    jz .L${opcode}_slow_path_equal  // Skip the comparison if the value class has no fields.
.L${opcode}_slow_path_cmp_loop:
    decl %edx
    movl (MIRROR_OBJECT_HEADER_SIZE)(%eax, %edx, 8), %ecx
    cmpl (MIRROR_OBJECT_HEADER_SIZE)(%ebx, %edx, 8), %ecx
    jne .L${opcode}_slow_path_content_differs
    movl (MIRROR_OBJECT_HEADER_SIZE + 4)(%eax, %edx, 8), %ecx
    cmpl (MIRROR_OBJECT_HEADER_SIZE + 4)(%ebx, %edx, 8), %ecx
    jne .L${opcode}_slow_path_content_differs
    testl %edx, %edx
    jnz .L${opcode}_slow_path_cmp_loop
.L${opcode}_slow_path_equal:
    popl %edx                               # Restore EDX/rIBASE
    popl %ebx                               # Restore EBX/rINST
%   bincmp_dispatch(revcmp == "ne")
.L${opcode}_slow_path_content_differs:
    movl MIRROR_OBJECT_CLASS_OFFSET(%eax), %ecx
    UNPOISON_HEAP_REF ecx
    testl LITERAL(CLASS_FLAG_NO_REFERENCE_FIELDS), MIRROR_CLASS_FLAGS_OFFSET(%ecx)
    jz .L${opcode}_slow_path_runtime_check
.L${opcode}_slow_path_not_equal:
    popl %edx                               # Restore EDX/rIBASE
    popl %ebx                               # Restore EBX/rINST
%   bincmp_dispatch(revcmp == "e")
.L${opcode}_slow_path_runtime_check:
    movl %ebx, %ecx
    call SYMBOL(art_quick_compare_value_objects)
    testl %eax, %eax
    jz .L${opcode}_slow_path_not_equal
    jmp .L${opcode}_slow_path_equal
.L${opcode}_read_barrier:
    call art_quick_read_barrier_mark_reg01 // ecx
    call art_quick_read_barrier_mark_reg02 // edx
    cmpl %edx, %ecx
    jne .L${opcode}_slow_path_not_equal
    jmp .L${opcode}_slow_path_compare_value_object
#else
    ud2
#endif
%   pass

%def zcmp(revcmp=""):
/*
 * Generic one-operand compare-and-branch operation.  Provide a "revcmp"
 * fragment that specifies the *reverse* comparison to perform, e.g.
 * for "if-le" you would use "gt".
 *
 * for: if-eqz, if-nez, if-ltz, if-gez, if-gtz, if-lez
 */
    /* if-cmp vAA, +BBBB */
    cmpl    $$0, VREG_ADDRESS(rINST)        # compare (vA, 0)
    j${revcmp} 1f
    movswl  2(rPC), rINST                   # fetch signed displacement
    BRANCH
1:
    ADVANCE_PC_FETCH_AND_GOTO_NEXT 2

%def op_goto():
/*
 * Unconditional branch, 8-bit offset.
 *
 * The branch distance is a signed code-unit offset, which we need to
 * double to get a byte offset.
 */
    /* goto +AA */
    movsbl  rINSTbl, rINST                  # rINST <- ssssssAA
    BRANCH

%def op_goto_16():
/*
 * Unconditional branch, 16-bit offset.
 *
 * The branch distance is a signed code-unit offset, which we need to
 * double to get a byte offset.
 */
    /* goto/16 +AAAA */
    movswl  2(rPC), rINST                   # rINST <- ssssAAAA
    BRANCH

%def op_goto_32():
/*
 * Unconditional branch, 32-bit offset.
 *
 * The branch distance is a signed code-unit offset, which we need to
 * double to get a byte offset.
 */
    /* goto/32 +AAAAAAAA */
    movl  2(rPC), rINST                   # rINST <- AAAAAAAA
    BRANCH

%def op_if_eq():
%  bincmp(revcmp="ne")

%def op_if_eqz():
%  zcmp(revcmp="ne")

%def op_if_ge():
%  bincmp(revcmp="l")

%def op_if_gez():
%  zcmp(revcmp="l")

%def op_if_gt():
%  bincmp(revcmp="le")

%def op_if_gtz():
%  zcmp(revcmp="le")

%def op_if_le():
%  bincmp(revcmp="g")

%def op_if_lez():
%  zcmp(revcmp="g")

%def op_if_lt():
%  bincmp(revcmp="ge")

%def op_if_ltz():
%  zcmp(revcmp="ge")

%def op_if_ne():
%  bincmp(revcmp="e")

%def op_if_nez():
%  zcmp(revcmp="e")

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
    movl    2(rPC), ARG0                # eax <- BBBBbbbb
    leal    (rPC,ARG0,2), ARG0          # eax <- PC + BBBBbbbb*2
    GET_VREG ARG1, rINST                # ecx <- vAA
    pushl   ARG1
    pushl   ARG0
    call    SYMBOL($func)
    addl MACRO_LITERAL(8), %esp
    RESTORE_IBASE
    FETCH_INST_CLEAR_OPCODE
    movl  %eax, rINST
    BRANCH

/*
 * Return a 32-bit value.
 */
%def op_return(is_object=False):
    GET_VREG %eax, rINST                    # eax <- vAA
%   if not is_object:
      // In case we're going back to compiled code, put the
      // result also in a xmm register.
      movd %eax, %xmm0
    CFI_REMEMBER_STATE
    movl -4(rREFS), %esp
    DROP_PARAMETERS_SAVES
    CFI_DEF_CFA(esp, CALLEE_SAVES_SIZE)
    RESTORE_ALL_CALLEE_SAVES
    ret
    CFI_RESTORE_STATE
    NTERP_DEF_CFA CFI_REFS

%def op_return_object():
%  op_return(is_object=True)

%def op_return_void():
    // Thread fence for constructor is a no-op on x86_64.
    CFI_REMEMBER_STATE
    movl -4(rREFS), %esp
    DROP_PARAMETERS_SAVES
    CFI_DEF_CFA(esp, CALLEE_SAVES_SIZE)
    RESTORE_ALL_CALLEE_SAVES
    ret
    CFI_RESTORE_STATE
    NTERP_DEF_CFA CFI_REFS

%def op_return_wide():
    // In case we're going back to compiled code, put the
    // result also in a xmm register.
    GET_WIDE_FP_VREG %xmm0, rINST
    GET_VREG %eax, rINST        # eax <- vAA
    GET_VREG_HIGH %edx, rINST   # edx <- vAA
    CFI_REMEMBER_STATE
    movl    -4(rREFS), %esp
    DROP_PARAMETERS_SAVES
    CFI_DEF_CFA(esp, CALLEE_SAVES_SIZE)
    RESTORE_ALL_CALLEE_SAVES
    ret
    CFI_RESTORE_STATE
    NTERP_DEF_CFA CFI_REFS

%def op_sparse_switch():
%  op_packed_switch(func="NterpDoSparseSwitch")

%def op_throw():
  EXPORT_PC
  GET_VREG ARG0, rINST                   # eax <- vAA (exception object)
  movl rSELF:THREAD_SELF_OFFSET, ARG1
  call SYMBOL(art_quick_deliver_exception)
  int3
