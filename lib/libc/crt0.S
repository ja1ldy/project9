/* SPDX-License-Identifier: ISC */
.section .text.start,"ax"
.global _start
_start:
    mov (%rsp),%rdi
    lea 8(%rsp),%rsi
    lea 16(%rsp,%rdi,8),%rdx
    mov %rdx,environ(%rip)
    and $-16,%rsp
    call main
    mov %eax,%edi
    call exit
    ud2
.section .note.GNU-stack,"",@progbits
