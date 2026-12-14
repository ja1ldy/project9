/* SPDX-License-Identifier: ISC */
.section .text
.code64
.altmacro
.macro VECTOR n
.global vector\n
vector\n:
    .if (\n != 8) && (\n != 10) && (\n != 11) && (\n != 12) && (\n != 13) && (\n != 14) && (\n != 17) && (\n != 21) && (\n != 29) && (\n != 30)
        pushq $0
    .endif
    pushq $\n
    .if \n >= 32
        jmp irq_common
    .else
        jmp trap_common
    .endif
.endm
.set i,0
.rept 256
    VECTOR %i
    .set i,i+1
.endr
trap_common:
    cli
    cld
    movq %rsp, %r12
    movq %rsp, %rdi
    andq $-16, %rsp
    call user_fault
    testl %eax,%eax
    jnz user_return
    movq %r12,%rdi
    call trap_fatal
1:  hlt
    jmp 1b
irq_common:
    cld
    pushq %rax
    pushq %rbx
    pushq %rcx
    pushq %rdx
    pushq %rsi
    pushq %rdi
    pushq %rbp
    pushq %r8
    pushq %r9
    pushq %r10
    pushq %r11
    pushq %r12
    pushq %r13
    pushq %r14
    pushq %r15
    movq %rsp, %r12
    movq 120(%rsp), %rdi
    andq $-16, %rsp
    call irq_dispatch
    movq %r12,%rdi
    call user_preempt
    testl %eax,%eax
    jnz user_return
    movq %r12, %rsp
    popq %r15
    popq %r14
    popq %r13
    popq %r12
    popq %r11
    popq %r10
    popq %r9
    popq %r8
    popq %rbp
    popq %rdi
    popq %rsi
    popq %rdx
    popq %rcx
    popq %rbx
    popq %rax
    addq $16, %rsp
    iretq
.section .rodata
.global vector_table
vector_table:
.macro PTR n
    .quad vector\n
.endm
.set i,0
.rept 256
    PTR %i
    .set i,i+1
.endr
.section .note.GNU-stack,"",@progbits
