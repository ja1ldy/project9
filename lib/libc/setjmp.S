/* SPDX-License-Identifier: ISC */
.text
.global setjmp
setjmp:
    mov %rbx,0(%rdi)
    mov %rbp,8(%rdi)
    mov %r12,16(%rdi)
    mov %r13,24(%rdi)
    mov %r14,32(%rdi)
    mov %r15,40(%rdi)
    lea 8(%rsp),%rax
    mov %rax,48(%rdi)
    mov (%rsp),%rax
    mov %rax,56(%rdi)
    xor %eax,%eax
    ret
.global longjmp
longjmp:
    mov %esi,%eax
    test %eax,%eax
    jnz 1f
    inc %eax
1:  mov 0(%rdi),%rbx
    mov 8(%rdi),%rbp
    mov 16(%rdi),%r12
    mov 24(%rdi),%r13
    mov 32(%rdi),%r14
    mov 40(%rdi),%r15
    mov 48(%rdi),%rsp
    jmp *56(%rdi)
/* save mask before capturing the caller frame, preserving arguments */
.global sigsetjmp
sigsetjmp:
    push %rdi
    call p9_sigjmp_save
    pop %rdi
    jmp setjmp
.global siglongjmp
siglongjmp:
    push %rdi
    push %rsi
    sub $8,%rsp
    call p9_sigjmp_restore
    add $8,%rsp
    pop %rsi
    pop %rdi
    jmp longjmp
.section .note.GNU-stack,"",@progbits
