/* SPDX-License-Identifier: ISC */
.section .text
.global user_enter,user_return,syscall_entry
/* call with entry, user stack, user cr3, initial argument. BSP only. */
user_enter:
    pushq %rbp
    pushq %rbx
    pushq %r12
    pushq %r13
    pushq %r14
    pushq %r15
    movq %rsp,user_saved_sp(%rip)
    movq %cr3,%rax
    movq %rax,user_saved_cr3(%rip)
    movq %rdx,%cr3
    pushq $0x33
    pushq %rsi
    pushq $0x202
    pushq $0x3b
    pushq %rdi
    movq %rcx,%rdi
    xorq %rax,%rax
    xorq %rbx,%rbx
    xorq %rcx,%rcx
    xorq %rdx,%rdx
    xorq %rsi,%rsi
    xorq %rbp,%rbp
    xorq %r8,%r8
    xorq %r9,%r9
    xorq %r10,%r10
    xorq %r11,%r11
    xorq %r12,%r12
    xorq %r13,%r13
    xorq %r14,%r14
    xorq %r15,%r15
    iretq
user_return:
    cli
    movq user_saved_cr3(%rip),%rax
    movq %rax,%cr3
    movq user_saved_sp(%rip),%rsp
    popq %r15
    popq %r14
    popq %r13
    popq %r12
    popq %rbx
    popq %rbp
    ret
syscall_entry:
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
    movq %rsp,%r12
    movq %rsp,%rdi
    andq $-16,%rsp
    call user_syscall
    testl %eax,%eax
    jnz user_return
    movq %r12,%rsp
restore_frame:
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
    iretq
.global user_resume
user_resume:
    pushq %rbp
    pushq %rbx
    pushq %r12
    pushq %r13
    pushq %r14
    pushq %r15
    movq %rsp,user_saved_sp(%rip)
    movq %cr3,%rax
    movq %rax,user_saved_cr3(%rip)
    movq %rsi,%cr3
    movq %rdi,%rsp
    jmp restore_frame
.section .bss
.balign 8
user_saved_sp: .quad 0
user_saved_cr3: .quad 0
.section .note.GNU-stack,"",@progbits
