/* SPDX-License-Identifier: ISC */
.section .rodata.ap,"a"
.code16
.global ap_start, ap_end
ap_start:
    cli
    cld
    movw %cs,%ax
    movw %ax,%ds
    lgdtl (ap_gdtr-ap_start)
    movl %cr0,%eax
    orl $1,%eax
    movl %eax,%cr0
    ljmpl $8,$(0x9000+ap_pm-ap_start)
.code32
ap_pm:
    movw $16,%ax
    movw %ax,%ds
    movw %ax,%es
    movw %ax,%ss
    movw %ax,%fs
    movw %ax,%gs
    movl %cr4,%eax
    orl $0x20,%eax
    movl %eax,%cr4
    movl $0x90000,%eax
    movl %eax,%cr3
    movl $0xc0000080,%ecx
    rdmsr
    orl $0x100,%eax
    testl $1,0x500c
    jz 1f
    orl $0x800,%eax
1:  wrmsr
    movl %cr0,%eax
    andl $0x9fffffff,%eax /* clear CD/NW after INIT */
    orl $0x80010000,%eax
    movl %eax,%cr0
    ljmpl $24,$(0x9000+ap_lm-ap_start)
.code64
ap_lm:
    movw $16,%ax
    movw %ax,%ds
    movw %ax,%es
    movw %ax,%ss
    movw %ax,%fs
    movw %ax,%gs
    movabsq $0xa000,%rax
    movq (%rax),%rsp
    xorq %rbp,%rbp
    movq 8(%rax),%rdi
    movq 16(%rax),%rax
    call *%rax
2:  cli
    hlt
    jmp 2b
.balign 8
ap_gdt:
    .quad 0,0x00cf9b000000ffff,0x00cf93000000ffff,0x00af9b000000ffff
ap_gdtr:
    .word ap_gdtr-ap_gdt-1
    .long 0x9000+ap_gdt-ap_start
ap_end:
.section .note.GNU-stack,"",@progbits
