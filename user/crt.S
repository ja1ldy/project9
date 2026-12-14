/* SPDX-License-Identifier: ISC */
.section .text.start,"ax"
.global _start
_start:
    movq (%rsp),%rdi
    leaq 8(%rsp),%rsi
    leaq 16(%rsp,%rdi,8),%rdx
    andq $-16,%rsp
    call shell_main
    movslq %eax,%rdi
    xorq %rax,%rax
    int $0x80
    ud2
.section .note.GNU-stack,"",@progbits
