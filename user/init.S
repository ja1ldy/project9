/* SPDX-License-Identifier: ISC */
/* Initial freestanding ELF64 ABI regression program, not /sbin/init. */
.global _start
.section .text
_start:
    testq %rdi,%rdi
    jnz fault
    movq $1,%rax
    int $0x80
    cmpq $1,%rax
    jne fail
    movq $2,%rax
    movq $1,%rdi
    leaq msg(%rip),%rsi
    movq $msg_end-msg,%rdx
    int $0x80
    cmpq $msg_end-msg,%rax
    jne fail
    movq $2,%rax
    movq $1,%rdi
    xorq %rsi,%rsi
    movq $1,%rdx
    int $0x80
    cmpq $-14,%rax
    jne fail
    movq $99,%rax
    int $0x80
    cmpq $-38,%rax
    jne fail
    cmpq $0,state(%rip)
    jne fail
    movq $42,state(%rip)
    cmpq $42,state(%rip)
    jne fail
    pushq $77
    popq %rax
    cmpq $77,%rax
    jne fail
    xorq %rdi,%rdi
    jmp finish
fail:
    movq $1,%rdi
finish:
    xorq %rax,%rax
    int $0x80
fault:
    ud2
.section .rodata
msg: .ascii "user0: hello from native ELF64 ring 3\n"
msg_end:
.section .bss
.balign 8
state: .skip 8
.section .note.GNU-stack,"",@progbits
