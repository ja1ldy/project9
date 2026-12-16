/* SPDX-License-Identifier: ISC */
.code16
.section .text
.global _start
_start:
    cli
    ljmp $0, $start
start:
    xorw %ax, %ax
    movw %ax, %ds
    movw %ax, %es
    movw %ax, %ss
    movw $0x7c00, %sp
    sti
    cld
    movb %dl, drive
    movw $3, %ax
    int $0x10
    movw $message, %si
    call puts
    movb drive, %dl
    movw $0x55aa, %bx
    movb $0x41, %ah
    int $0x13
    jc error
    cmpw $0xaa55, %bx
    jne error
    testw $1, %cx
    jz error
    int $0x12
    cmpw $616, %ax
    jb memory_error
    /* gpt installation places the kernel beyond the primary metadata */
    cmpl $0x50473950, 0x7db8
    jne 1f
    movl $2048, dap+8
1:  movw $16, chunks
next_chunk:
    movw $3, %bp
retry:
    movw $64, dap+2
    movw $dap, %si
    movb drive, %dl
    movb $0x42, %ah
    int $0x13
    jnc chunk_ok
    xorw %ax, %ax
    movb drive, %dl
    int $0x13
    decw %bp
    jnz retry
    jmp error
memory_error:
    movw $memory_failure, %si
    jmp fatal
error:
    movw $failure, %si
fatal:
    call puts
    cli
1:  hlt
    jmp 1b
chunk_ok:
    decw chunks
    jz loaded
    addw $0x800, dap+6
    addl $64, dap+8
    jmp next_chunk
loaded:
    movb drive, %dl
    ljmp $0x1000, $0
puts:
    lodsb
    testb %al, %al
    jz 1f
    movw $0x0007, %bx
    movb $0x0e, %ah
    int $0x10
    jmp puts
1:  ret
message: .asciz "Project9/amd64 BIOS bootstrap\r\n"
failure: .asciz "boot: disk read failed\r\n"
memory_failure: .asciz "boot: insufficient conventional memory\r\n"
drive: .byte 0
chunks: .word 0
.balign 4
dap:
    .byte 16, 0
    .word 64, 0, 0x1000
    .quad 1
.org 510
.word 0xaa55
.section .note.GNU-stack,"",@progbits
