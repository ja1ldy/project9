/* SPDX-License-Identifier: ISC */
.section .text.start,"ax"
.global _start
_start:
    andq $-16,%rsp
    call shell_main
    movslq %eax,%rdi
    xorq %rax,%rax
    int $0x80
    ud2
.section .note.GNU-stack,"",@progbits
