%def bincmp(revcmp=""):
/*
 * Generic two-operand compare-and-branch operation.  Provide a "revcmp"
 * fragment that specifies the *reverse* comparison to perform, e.g.
 * for "if-le" you would use "gt".
 *
 * For: if-eq, if-ne, if-lt, if-ge, if-gt, if-le
 */
    /* if-cmp vA, vB, +CCCC */
    movl     rINST, %ecx                     # rcx <- A+
    sarl     $$4, rINST                      # rINST <- B
    andb     $$0xf, %cl                      # rcx <- A
    GET_VREG %eax, %rcx                      # eax <- vA
    cmpl     VREG_ADDRESS(rINSTq), %eax
#ifdef VALUE_CLASSES_ARE_ENABLED
//  Here and in `bincmp_slow_path`:
//    * `eax` stores vA, `r8` - vA.getClass()
//    * `r11` stores vB, `esi` - vB.getClass()
%   slow_path = ""
%   if revcmp == "ne" or revcmp == "e":
%     slow_path = add_slow_path(bincmp_slow_path, revcmp)
%   pass
%   if revcmp == "ne":
      je 1f
      // References are different. If either is null, then vA != vB.
      cmpl $$0, VREG_REF_ADDRESS(%rcx)
      je 2f
      cmpl $$0, VREG_REF_ADDRESS(rINSTq)
      je 2f
      movl VREG_REF_ADDRESS(%rcx), %eax
      movl MIRROR_OBJECT_CLASS_OFFSET(%rax), %r8d
      UNPOISON_HEAP_REF r8d
      testl LITERAL(CLASS_FLAGS_CLASS_IS_VALUE), MIRROR_CLASS_FLAGS_OFFSET(%r8)
      jnz ${slow_path}
      jmp 2f
%   elif revcmp == "e":
      je 2f // If references are equal, then vA != vB is false.
      cmpl $$0, VREG_REF_ADDRESS(%rcx)
      je 1f
      cmpl $$0, VREG_REF_ADDRESS(rINSTq)
      je 1f
      movl VREG_REF_ADDRESS(%rcx), %eax
      movl MIRROR_OBJECT_CLASS_OFFSET(%rax), %r8d
      UNPOISON_HEAP_REF r8d
      testl LITERAL(CLASS_FLAGS_CLASS_IS_VALUE), MIRROR_CLASS_FLAGS_OFFSET(%r8)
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
      movswq 2(rPC), rINSTq                 # Get signed branch offset
      BRANCH
%   else:
      ADVANCE_PC_FETCH_AND_GOTO_NEXT 2
%   pass

%def bincmp_slow_path(revcmp):
#ifdef VALUE_CLASSES_ARE_ENABLED
    movl VREG_REF_ADDRESS(rINSTq), %r11d
    movl MIRROR_OBJECT_CLASS_OFFSET(%r11), %esi
    UNPOISON_HEAP_REF esi
    cmpq $$0, rSELF:THREAD_READ_BARRIER_MARK_REG00_OFFSET
    jne .L${opcode}_read_barrier
    cmpl %esi, %r8d
    jne .L${opcode}_slow_path_not_equal
.L${opcode}_slow_path_compare_value_object:
    // Compare the contents of the two objects, including any padding for `kObjectAlignment`.
    // TODO: Update this when implementing the reduced 32-bit header, b/484909677 .
#if MIRROR_OBJECT_HEADER_SIZE != 8 || OBJECT_ALIGNMENT != 8
#error "Unexpected object header size and/or alignment."
#endif
    movl MIRROR_CLASS_OBJECT_SIZE_OFFSET(%r8), %ecx
    decl %ecx
    shrl $$3, %ecx
    jz .L${opcode}_slow_path_equal  // Skip the comparison if the value class has no fields.
    leaq MIRROR_OBJECT_HEADER_SIZE(%rax), %rdi
    leaq MIRROR_OBJECT_HEADER_SIZE(%r11), %rsi
    repe cmpsq
    jne .L${opcode}_slow_path_content_differs
.L${opcode}_slow_path_equal:
%   bincmp_dispatch(revcmp == "ne")
.L${opcode}_slow_path_content_differs:
    testl LITERAL(CLASS_FLAG_NO_REFERENCE_FIELDS), MIRROR_CLASS_FLAGS_OFFSET(%r8)
    jz .L${opcode}_slow_path_runtime_check
.L${opcode}_slow_path_not_equal:
%   bincmp_dispatch(revcmp == "e")
.L${opcode}_slow_path_runtime_check:
    movl %eax, %edi
    movl %r11d, %esi
    call SYMBOL(art_quick_compare_value_objects)
    testl %eax, %eax
    jz .L${opcode}_slow_path_not_equal
    jmp .L${opcode}_slow_path_equal
.L${opcode}_read_barrier:
    call art_quick_read_barrier_mark_reg06 // rsi
    call art_quick_read_barrier_mark_reg08 // r8
    cmpl %esi, %r8d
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
    cmpl    $$0, VREG_ADDRESS(rINSTq)       # compare (vA, 0)
    j${revcmp}   1f
    movswq  2(rPC), rINSTq                  # fetch signed displacement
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
    movsbq  rINSTbl, rINSTq                 # rINSTq <- ssssssAA
    BRANCH

%def op_goto_16():
/*
 * Unconditional branch, 16-bit offset.
 *
 * The branch distance is a signed code-unit offset, which we need to
 * double to get a byte offset.
 */
    /* goto/16 +AAAA */
    movswq  2(rPC), rINSTq                  # rINSTq <- ssssAAAA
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
    movslq  2(rPC), rINSTq                  # rINSTq <- AAAAAAAA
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
    movslq  2(rPC), OUT_ARG0                # rcx <- ssssssssBBBBbbbb
    leaq    (rPC,OUT_ARG0,2), OUT_ARG0      # rcx <- PC + ssssssssBBBBbbbb*2
    GET_VREG OUT_32_ARG1, rINSTq            # eax <- vAA
    call    SYMBOL($func)
    movslq  %eax, rINSTq
    BRANCH

/*
 * Return a 32-bit value.
 */
%def op_return(is_object=False):
    GET_VREG %eax, rINSTq                   # eax <- vAA
%   if not is_object:
      // In case we're going back to compiled code, put the
      // result also in a xmm register.
      movd %eax, %xmm0
    CFI_REMEMBER_STATE
    movq -8(rREFS), %rsp
    CFI_DEF_CFA(rsp, CALLEE_SAVES_SIZE)
    RESTORE_ALL_CALLEE_SAVES
    ret
    CFI_RESTORE_STATE

%def op_return_object():
%  op_return(is_object=True)

%def op_return_void():
    // Thread fence for constructor is a no-op on x86_64.
    CFI_REMEMBER_STATE
    movq -8(rREFS), %rsp
    CFI_DEF_CFA(rsp, CALLEE_SAVES_SIZE)
    RESTORE_ALL_CALLEE_SAVES
    ret
    CFI_RESTORE_STATE

%def op_return_wide():
    GET_WIDE_VREG %rax, rINSTq   # eax <- vAA
    // In case we're going back to compiled code, put the
    // result also in a xmm register.
    movq    %rax, %xmm0
    CFI_REMEMBER_STATE
    movq    -8(rREFS), %rsp
    CFI_DEF_CFA(rsp, CALLEE_SAVES_SIZE)
    RESTORE_ALL_CALLEE_SAVES
    ret
    CFI_RESTORE_STATE

%def op_sparse_switch():
%  op_packed_switch(func="NterpDoSparseSwitch")

%def op_throw():
  EXPORT_PC
  GET_VREG %edi, rINSTq                   # edi<- vAA (exception object)
  movq rSELF:THREAD_SELF_OFFSET, %rsi
  call SYMBOL(art_quick_deliver_exception)
  int3
