/* SPDX-License-Identifier: ISC */
.set INFO, 0x5000
.set MAP, 0x5020
.set VBE, 0x6000
.set VBECTRL, 0x6100
.set VBEDIAG, 0x6300
.set VIDEO_STAGE, 0x6310
.set BIOS_IDTR, 0x6318
.set BIOS_PIC, 0x631e
.set PML4, 0x90000
.set PDPT, 0x91000
.set PD, 0x92000
.set PT, 0x93000
.set STACK_TOP, 0x9a000
.set GUARD, 0x95000
.section .boot16,"ax"
.code16
.global boot16_start
boot16_start:
    cli
    movw %cs, %ax
    movw %ax, %ds
    xorw %ax, %ax
    movw %ax, %es
    movw %ax, %ss
    movw $0x7c00, %sp
    sti
    cld
    movl $0x50394249, %es:INFO
    movl $0, %es:INFO+4
    movzbl %dl, %eax
    movl %eax, %es:INFO+8
    movl $0, %es:INFO+12
    movl $0, %es:INFO+16
    movl $0, %es:INFO+20
    movl $0, %es:INFO+24
    movl $0, %es:INFO+28
    movl $0, %es:VBEDIAG
    movl $0, %es:VBEDIAG+4
    movl $0, %es:VBEDIAG+8
    movl $0, %es:VBEDIAG+12
    movb $0, %es:VIDEO_STAGE
    /* The disk signature selects the default image, not a BIOS menu. */
    cmpl $0x44523950, %es:0x7db8
    jne 1f
    movl $2, %es:INFO+4
1:  movl %es:INFO+4, %eax
    movb %al, (default_mode-boot16_start)
    movw $(banner-boot16_start), %si
    call puts16
    movw $(prompt_text-boot16_start), %si
    call puts16
    xorw %ax, %ax
    int $0x1a
    movw %dx, %bp
boot_wait:
    movb $1, %ah
    int $0x16
    jnz first_key
    xorw %ax, %ax
    int $0x1a
    subw %bp, %dx
    cmpw $91, %dx
    jb boot_wait
    jmp boot_selected
first_key:
    xorw %ax, %ax
    int $0x16
    jmp prompt_first
prompt:
    movw $(prompt_text-boot16_start), %si
    call puts16
    xorw %ax, %ax
    int $0x16
prompt_first:
    movw $(command-boot16_start), %di
    xorw %cx, %cx
    jmp prompt_char
prompt_read:
    xorw %ax, %ax
    int $0x16
prompt_char:
    cmpb $13, %al
    je prompt_done
    cmpb $8, %al
    je prompt_back
    cmpb $32, %al
    jb prompt_read
    cmpb $126, %al
    ja prompt_read
    cmpw $31, %cx
    jae prompt_read
    movb %al, (%di)
    incw %di
    incw %cx
    call putc16
    jmp prompt_read
prompt_back:
    testw %cx, %cx
    jz prompt_read
    decw %di
    decw %cx
    movb $8, %al
    call putc16
    movb $32, %al
    call putc16
    movb $8, %al
    call putc16
    jmp prompt_read
prompt_done:
    movb $0, (%di)
    movw $(newline-boot16_start), %si
    call puts16
    cmpb $0, (command-boot16_start)
    je boot_selected
    movw $(cmd_boot-boot16_start), %si
    call command_eq
    je boot_selected
    movw $(cmd_rd-boot16_start), %si
    call command_eq
    je rescue
    movw $(cmd_normal-boot16_start), %si
    call command_eq
    je normal
    movw $(cmd_single-boot16_start), %si
    call command_eq
    je single
    movw $(cmd_text-boot16_start), %si
    call command_eq
    je text_boot
    movw $(cmd_gm45-boot16_start), %si
    call command_eq
    je gm45_boot
    movw $(cmd_vbe-boot16_start), %si
    call command_eq
    je vbe_boot
    movw $(cmd_write-boot16_start), %si
    call command_eq
    je write_boot
    movw $(cmd_reboot-boot16_start), %si
    call command_eq
    jne show_help
    int $0x19
show_help:
    movw $(help-boot16_start), %si
    call puts16
    jmp prompt
command_eq:
    movw $(command-boot16_start), %di
1:  lodsb
    cmpb (%di), %al
    jne 2f
    incw %di
    testb %al, %al
    jnz 1b
2:  ret
rescue:
    cmpb $2, (default_mode-boot16_start)
    jne no_rd
    movl $2, %es:INFO+4
    jmp boot_selected
no_rd:
    movw $(rd_missing-boot16_start), %si
    call puts16
    jmp prompt
gm45_boot:
    movl $2, %es:INFO+28
    jmp boot_selected
vbe_boot:
    movl $3, %es:INFO+28
    jmp boot_selected
write_boot:
    orl $4, %es:INFO+12
    jmp boot_selected
text_boot:
    movl $1, %es:INFO+28
    jmp boot_selected
single:
    movl $1, %es:INFO+4
    jmp boot_selected
normal:
    movl $0, %es:INFO+4
boot_selected:
    movw $(loading-boot16_start), %si
    call puts16
    /* collect the bios memory map before leaving real mode */
    xorw %ax, %ax
    movw %ax, %es
    movw $MAP, %di
    xorl %ebx, %ebx
e820_next:
    movl $1, %es:20(%di)
    movl $0xe820, %eax
    movl $0x534d4150, %edx
    movl $24, %ecx
    int $0x15
    jc e820_incomplete
    cmpl $0x534d4150, %eax
    jne e820_incomplete
    cmpl $20, %ecx
    jb e820_incomplete
    cmpl $24, %ecx
    jae 1f
    movl $1, %es:20(%di)
1:  incl %es:INFO+16
    addw $24, %di
    testl %ebx, %ebx
    jz e820_done
    cmpl $128, %es:INFO+16
    jb e820_next
e820_incomplete:
    movl $1, %es:INFO+20
e820_done:
    /* bss is above 1 mib; require a usable e820 region before clearing it */
    cmpl $0, %es:INFO+20
    jne bad_memory
    movl %es:INFO+16, %ecx
    movw $MAP, %di
bss_region:
    testl %ecx, %ecx
    jz bad_memory
    cmpl $1, %es:16(%di)
    jne bss_next
    testl $1, %es:20(%di)
    jz bss_next
    cmpl $0, %es:4(%di)
    jne bss_next
    movl %es:(%di), %eax
    cmpl $__bss_start, %eax
    ja bss_next
    cmpl $0, %es:12(%di)
    jne bss_region_ok
    addl %es:8(%di), %eax
    jc bss_region_ok
    cmpl $__bss_end, %eax
    jae bss_region_ok
bss_next:
    addw $24, %di
    decl %ecx
    jmp bss_region
bad_memory:
    movw $(bad_ram-boot16_start), %si
    call puts16
    cli
1:  hlt
    jmp 1b
bss_region_ok:
    /* verify cpuid and long mode support */
    pushfl
    popl %eax
    movl %eax, %ecx
    xorl $0x200000, %eax
    pushl %eax
    popfl
    pushfl
    popl %eax
    pushl %ecx
    popfl
    xorl %ecx, %eax
    testl $0x200000, %eax
    jz unsupported
    movl $0x80000000, %eax
    cpuid
    cmpl $0x80000001, %eax
    jb unsupported
    movl $0x80000001, %eax
    cpuid
    testl $0x20000000, %edx
    jz unsupported
    testl $0x00100000, %edx
    jz 1f
    orl $1, %es:INFO+12
1:  movl $1, %eax
    cpuid
    testl $0x10, %edx
    jz 2f
    orl $2, %es:INFO+12
2:  cli
    inb $0x92, %al
    orb $2, %al
    andb $0xfe, %al
    outb %al, $0x92
    cmpl $2, %es:INFO+4
    jne enter_kernel
    sti
    call ram_load
enter_kernel:
    cli
    sidtl %es:BIOS_IDTR
    inb $0x21, %al
    movb %al, %es:BIOS_PIC
    inb $0xa1, %al
    movb %al, %es:BIOS_PIC+1
    /* enter long mode with the bios text console still active */
enter_protected:
    cli
    movb $0x80, %al
    outb %al, $0x70
    /* reenable a20 after firmware calls */
    inb $0x92, %al
    orb $2, %al
    andb $0xfe, %al
    outb %al, $0x92
    lgdt (gdt_ptr-boot16_start)
    movl %cr0, %eax
    orl $1, %eax
    movl %eax, %cr0
    ljmpl $0x08, $pm_entry
unsupported:
    movw $(bad_cpu-boot16_start), %si
    call puts16
    cli
1:  hlt
    jmp 1b
/* find a 1024x768 linear seed for native graphics or firmware fallback */
vbe_setup:
    movw $1, %es:VBEDIAG
    call vbe_panel
    jnc vbe_done
vbe_fixed:
    movw $(vbe_modes-boot16_start), %si
vbe_try:
    lodsw
    testw %ax, %ax
    jz vbe_fail
    movw %ax, %cx
    call vbe_query
    jc vbe_try
    cmpw $1024, %es:VBE+18
    jne vbe_try
    cmpw $768, %es:VBE+20
    jne vbe_try
    call vbe_set
    jc vbe_try
vbe_done:
    ret

/* keep the controller response intact while querying individual modes */
vbe_panel:
    xorw %ax, %ax
    movw $VBECTRL, %di
    movw $256, %cx
    cld
    rep stosw
    movl $0x32454256, %es:VBECTRL
    movw $VBECTRL, %di
    pushw %ds
    pushw %es
    movw $0x4f00, %ax
    int $0x10
    popw %es
    popw %ds
    cmpw $0x004f, %ax
    jne vbe_panel_fail
    cmpl $0x41534556, %es:VBECTRL
    jne vbe_panel_fail
    cmpw $0x0200, %es:VBECTRL+4
    jb vbe_panel_fail
    movw %es:VBECTRL+4, %ax
    movw %ax, %es:VBEDIAG+2
    movzwl %es:VBECTRL+16, %eax
    shll $4, %eax
    movzwl %es:VBECTRL+14, %ecx
    addl %ecx, %eax
    movl %eax, (vbe_list-boot16_start)
    movw $1, %es:VBEDIAG+12
    movw $512, (vbe_remaining-boot16_start)
    movw $(vbe_candidates-boot16_start), %di
    movw $2, %cx
1:  movw $0xffff, (%di)
    addw $2, %di
    loop 1b
vbe_panel_next:
    cmpw $0, (vbe_remaining-boot16_start)
    je vbe_panel_choose
    decw (vbe_remaining-boot16_start)
    movl (vbe_list-boot16_start), %eax
    cmpl $0x400, %eax
    jb vbe_panel_fail
    cmpl $0xffffe, %eax
    ja vbe_panel_fail
    addl $2, (vbe_list-boot16_start)
    movw %ax, %bx
    andw $15, %bx
    shrl $4, %eax
    pushw %fs
    movw %ax, %fs
    movw %fs:(%bx), %cx
    popw %fs
    cmpw $0xffff, %cx
    je vbe_panel_choose
    testw $0xc000, %cx
    jnz vbe_panel_next
    call vbe_query
    jc vbe_panel_next
    cmpw $768, %es:VBE+20
    jne vbe_panel_next
    xorw %bx, %bx
    cmpw $1024, %es:VBE+18
    jne vbe_panel_next
vbe_candidate:
    cmpb $32, %es:VBE+25
    je 1f
    addw $2, %bx
1:  movw %cx, (vbe_candidates-boot16_start)(%bx)
    incw %es:VBEDIAG+10
    jmp vbe_panel_next
vbe_panel_choose:
    movw $0, %es:VBEDIAG+12
    movw $(vbe_candidates-boot16_start), %si
vbe_candidate_try:
    cmpw $(vbe_candidates_end-boot16_start), %si
    jae vbe_panel_fail
    lodsw
    cmpw $0xffff, %ax
    je vbe_candidate_try
    movw %ax, %cx
    call vbe_query
    jc vbe_candidate_try
    call vbe_set
    jc vbe_candidate_try
    ret
vbe_panel_fail:
    movw $0, %es:VBEDIAG+12
    stc
    ret

/* query a linear direct color mode into the reserved low memory buffer */
vbe_query:
    pushw %cx
    pushw %si
    pushw %ds
    pushw %es
    xorw %ax, %ax
    movw $VBE, %di
    pushw %cx
    movw $128, %cx
    cld
    rep stosw
    popw %cx
    movw $VBE, %di
    movw $0x4f01, %ax
    int $0x10
    popw %es
    popw %ds
    popw %si
    popw %cx
    cmpw $0x004f, %ax
    jne vbe_query_fail
    cmpw $0, %es:VBEDIAG+12
    je 5f
    incw %es:VBEDIAG+4
    cmpw $768, %es:VBE+20
    jne 5f
    cmpw $1366, %es:VBE+18
    jne 6f
    incw %es:VBEDIAG+6
    jmp 5f
6:  cmpw $1360, %es:VBE+18
    jne 5f
    incw %es:VBEDIAG+8
5:  /* linear extension fields are only defined in vbe 3 */
    cmpw $0x0200, %es:VBEDIAG+2
    jb 7f
    cmpw $0x0300, %es:VBEDIAG+2
    jae 7f
    movw $0, %es:VBE+50
    movl $0, %es:VBE+54
    movw $0, %es:VBE+58
7:  movw %es:VBE, %ax
    andw $0x0091, %ax
    cmpw $0x0091, %ax
    jne vbe_query_fail
    cmpb $6, %es:VBE+27
    jne vbe_query_fail
    cmpb $24, %es:VBE+25
    je vbe_depth_ok
    cmpb $32, %es:VBE+25
    jne vbe_query_fail
vbe_depth_ok:
    movzwl %es:VBE+18, %eax
    cmpw $640, %ax
    jb vbe_query_fail
    cmpw $1366, %ax
    ja vbe_query_fail
    movzwl %es:VBE+20, %edx
    cmpw $400, %dx
    jb vbe_query_fail
    cmpw $1024, %dx
    ja vbe_query_fail
    movzbl %es:VBE+25, %ebx
    shrl $3, %ebx
    imull %ebx, %eax
    movzwl %es:VBE+50, %edx
    testl %edx, %edx
    jnz 1f
    movzwl %es:VBE+16, %edx
1:  cmpl %eax, %edx
    jb vbe_query_fail
    cmpl $8192, %edx
    ja vbe_query_fail
    cmpl $4, %ebx
    jne 2f
    testl $3, %edx
    jnz vbe_query_fail
2:  movzwl %es:VBE+20, %eax
    imull %edx, %eax
    cmpl $0x800000, %eax
    ja vbe_query_fail
    movl %es:VBE+40, %edx
    cmpl $0x200000, %edx
    jb vbe_query_fail
    testl $4095, %edx
    jnz vbe_query_fail
    addl %edx, %eax
    jnc 3f
    testl %eax, %eax
    jnz vbe_query_fail
3:  movw $VBE+31, %di
    movb %es:VBE+54, %al
    orb %es:VBE+56, %al
    orb %es:VBE+58, %al
    jz 4f
    movw $VBE+54, %di
4:  cmpb $8, %es:(%di)
    jne vbe_query_fail
    cmpb $8, %es:2(%di)
    jne vbe_query_fail
    cmpb $8, %es:4(%di)
    jne vbe_query_fail
    movb %es:1(%di), %al
    movb %es:3(%di), %dl
    movb %es:5(%di), %bl
    cmpb %dl, %al
    je vbe_query_fail
    cmpb %bl, %al
    je vbe_query_fail
    cmpb %bl, %dl
    je vbe_query_fail
    cmpb %es:VBE+25, %al
    jae vbe_query_fail
    cmpb %es:VBE+25, %dl
    jae vbe_query_fail
    cmpb %es:VBE+25, %bl
    jae vbe_query_fail
    orb %dl, %al
    orb %bl, %al
    testb $7, %al
    jnz vbe_query_fail
    clc
    ret
vbe_query_fail:
    stc
    ret
vbe_set:
    movw %cx, %bx
    orw $0x4000, %bx
    pushw %cx
    pushw %si
    pushw %ds
    pushw %es
    movw $0x4f02, %ax
    int $0x10
    popw %es
    popw %ds
    popw %si
    popw %cx
    cmpw $0x004f, %ax
    jne vbe_query_fail
    movzwl %cx, %eax
    movl %eax, %es:INFO+24
    clc
    ret
vbe_fail:
    movl $0, %es:INFO+24
    pushw %ds
    pushw %es
    movw $3, %ax
    int $0x10
    popw %es
    popw %ds
    ret
vbe_modes: .word 0x144, 0x118, 0x143, 0x117, 0
vbe_list: .long 0
vbe_remaining: .word 0
vbe_candidates: .word 0xffff,0xffff
vbe_candidates_end:
puts16:
    lodsb
    testb %al, %al
    jz 1f
    call putc16
    jmp puts16
1:  ret
putc16:
    pushw %bx
    pushw %cx
    pushw %dx
    pushw %si
    pushw %di
    movw $7, %bx
    movb $0x0e, %ah
    int $0x10
    popw %di
    popw %si
    popw %dx
    popw %cx
    popw %bx
    ret
.balign 8
gdt:
    .quad 0
    .quad 0x00cf9b000000ffff
    .quad 0x00cf93000000ffff
    .quad 0x00af9b000000ffff
    .quad 0x00009b010000ffff
    .quad 0x000093000000ffff
gdt_end:
gdt_ptr:
    .word gdt_end-gdt-1
    .long gdt
banner: .asciz "\r\n>> Project9/amd64 BOOT [0.1]\r\n"
prompt_text: .asciz "boot> "
cmd_boot: .asciz "boot"
cmd_rd: .asciz "boot /p9.rd"
cmd_normal: .asciz "boot /p9"
cmd_single: .asciz "boot -s"
cmd_text: .asciz "boot -t"
cmd_gm45: .asciz "boot -g"
cmd_vbe: .asciz "boot -v"
cmd_write: .asciz "boot -w"
cmd_reboot: .asciz "reboot"
help: .asciz "boot | boot /p9 | boot /p9.rd | boot -s | boot -t | boot -g | boot -v | boot -w | reboot | help\r\n"
rd_missing: .asciz "boot: no installer payload\r\n"
newline: .asciz "\r\n"
loading: .asciz "\r\nloading project9 kernel\r\n"
bad_ram: .asciz "boot: kernel bss requires usable extended memory\r\n"
bad_cpu: .asciz "boot: amd64 long mode required\r\n"
default_mode: .byte 0
command: .space 32
/* reserve the ram payload after checking the firmware memory map
 * copy each bios read through the conventional memory bounce buffer */
ram_load:
    movl %es:INFO+16, %ecx
    cmpl $128, %ecx
    jae ram_fail
    movw $MAP, %di
    xorl %ebp, %ebp
ram_check:
    testl %ecx, %ecx
    jz ram_checked
    testl $1, %es:20(%di)
    jz ram_next
    cmpl $0, %es:4(%di)
    jne ram_next
    movl %es:8(%di), %eax
    movl %es:12(%di), %edx
    orl %eax, %edx
    jz ram_next
    cmpl $0x3400000, %es:(%di)
    jae ram_next
    movl %es:12(%di), %edx
    addl %es:(%di), %eax
    adcl $0, %edx
    jc ram_fail
    testl %edx, %edx
    jnz ram_overlap
    cmpl $0x400000, %eax
    jbe ram_next
ram_overlap:
    cmpl $1, %es:16(%di)
    jne ram_fail
    cmpl $0x400000, %es:(%di)
    ja ram_next
    testl %edx, %edx
    jnz ram_cover
    cmpl $0x3400000, %eax
    jb ram_next
ram_cover:
    movl $1, %ebp
ram_next:
    addw $24, %di
    decl %ecx
    jmp ram_check
ram_checked:
    testl %ebp, %ebp
    jz ram_fail
    movl $0x400000, %es:(%di)
    movl $0, %es:4(%di)
    movl $0x3000000, %es:8(%di)
    movl $0, %es:12(%di)
    movl $2, %es:16(%di)
    movl $1, %es:20(%di)
    incl %es:INFO+16
    movw $(rd_loading-boot16_start), %si
    call puts16
    movl $0x400000, (rd_dest-boot16_start)
    movl $32768, (rd_dap+8-boot16_start)
ram_read:
    movw $64, (rd_dap+2-boot16_start)
    movw $(rd_dap-boot16_start), %si
    movb %es:INFO+8, %dl
    pushw %ds
    pushw %es
    movb $0x42, %ah
    int $0x13
    popw %es
    popw %ds
    jc ram_fail
    cmpw $64, (rd_dap+2-boot16_start)
    jne ram_fail
    cli
    lgdt (gdt_ptr-boot16_start)
    movl %cr0, %eax
    orl $1, %eax
    movl %eax, %cr0
    ljmpl $0x08, $ram_copy_pm
.code32
ram_copy_pm:
    movw $0x10, %ax
    movw %ax, %ds
    movw %ax, %es
    movl rd_dest, %edi
    movl $0x8000, %esi
    movl $8192, %ecx
    cld
    rep movsl
    movl %edi, rd_dest
    ljmp $0x20, $(ram_copy_16-boot16_start)
.code16
ram_copy_16:
    /* 16-bit protected code segment based at 0x10000 */
    movl %cr0, %eax
    andl $~1, %eax
    movl %eax, %cr0
    ljmp $0x1000, $(ram_copy_real-boot16_start)
ram_copy_real:
    movw %cs, %ax
    movw %ax, %ds
    xorw %ax, %ax
    movw %ax, %es
    sti
    addl $64, (rd_dap+8-boot16_start)
    cmpl $0x3400000, (rd_dest-boot16_start)
    jb ram_read
    movw $(rd_loaded-boot16_start), %si
    call puts16
    ret
ram_fail:
    movw $(rd_failed-boot16_start), %si
    call puts16
    cli
1:  hlt
    jmp 1b
rd_loading: .asciz "loading ramdisk\r\n"
rd_loaded: .asciz "ramdisk loaded\r\n"
rd_failed: .asciz "boot: ramdisk read or memory validation failed\r\n"
.balign 4
rd_dest: .long 0
rd_dap:
    .byte 16,0
    .word 64,0,0x800
    .quad 32768
.code32
pm_entry:
    movw $0x10, %ax
    movw %ax, %ds
    movw %ax, %es
    movw %ax, %ss
    movw %ax, %fs
    movw %ax, %gs
    movl $STACK_TOP, %esp
    cld
    xorl %eax, %eax
    movl $PML4, %edi
    movl $4096, %ecx
    rep stosl
    movl $(PDPT|3), PML4
    movl $(PD|3), PDPT
    movl $(PT|3), PD
    /* identity map only the first 2 mib with individual page permissions */
    movl $PT, %edi
    movl $0x1000, %ebx
    addl $8, %edi
map_page:
    cmpl $GUARD, %ebx
    je map_next
    movl %ebx, %eax
    orl $3, %eax
    xorl %edx, %edx
    testl $1, INFO+12
    jz 1f
    movl $0x80000000, %edx
1:  cmpl $boot16_start, %ebx
    jb 3f
    cmpl $__text_end, %ebx
    jae 2f
    andl $~2, %eax
    xorl %edx, %edx
    jmp 3f
2:  cmpl $__data_start, %ebx
    jae 3f
    andl $~2, %eax
3:  movl %eax, (%edi)
    movl %edx, 4(%edi)
map_next:
    addl $8, %edi
    addl $4096, %ebx
    cmpl $0x200000, %ebx
    jb map_page
    movl %cr4, %eax
    orl $0x20, %eax
    movl %eax, %cr4
    movl $PML4, %eax
    movl %eax, %cr3
    movl $0xc0000080, %ecx
    rdmsr
    orl $0x100, %eax
    testl $1, INFO+12
    jz 1f
    orl $0x800, %eax
1:  wrmsr
    movl %cr0, %eax
    orl $0x80010000, %eax
    movl %eax, %cr0
    ljmp $0x18, $lm_entry
.code64
lm_entry:
    movw $0x10, %ax
    movw %ax, %ds
    movw %ax, %es
    movw %ax, %ss
    movw %ax, %fs
    movw %ax, %gs
    movq $STACK_TOP, %rsp
    xorq %rbp, %rbp
    cld
    cmpb $0, VIDEO_STAGE
    jne graphics_resume
    leaq __bss_start(%rip), %rdi
    leaq __bss_end(%rip), %rcx
    subq %rdi, %rcx
    xorl %eax, %eax
    rep stosb
    movl $INFO, %edi
    call kernel_early
    cmpl $1, INFO+28
    je kernel_continue
    movb $1, VIDEO_STAGE
    jmp firmware_video
graphics_resume:
    movl $INFO, %edi
    cmpb $2, VIDEO_STAGE
    je text_restored
    call kernel_graphics
    testl %eax, %eax
    jz kernel_continue
    movb $2, VIDEO_STAGE
    jmp firmware_video
text_restored:
    call kernel_text_restored
kernel_continue:
    movl $INFO, %edi
    call kernel_main
1:  cli
    hlt
    jmp 1b
/* return to bios only before permanent kernel mappings and interrupt setup */
.code64
firmware_video:
    cli
    pushq $0x08
    leaq video_compat(%rip), %rax
    pushq %rax
    lretq
.code32
video_compat:
    movl %cr0, %eax
    andl $~0x80010000, %eax
    movl %eax, %cr0
    movl $0xc0000080, %ecx
    rdmsr
    andl $~0x900, %eax
    wrmsr
    movl %cr4, %eax
    andl $~0x20, %eax
    movl %eax, %cr4
    xorl %eax, %eax
    movl %eax, %cr3
    ljmp $0x20, $(video_pm16-boot16_start)
.code16
video_pm16:
    movw $0x28, %ax
    movw %ax, %ds
    movw %ax, %es
    movw %ax, %fs
    movw %ax, %gs
    movw %ax, %ss
    movw $0x7c00, %sp
    movl %cr0, %eax
    andl $~1, %eax
    movl %eax, %cr0
    ljmp $0x1000, $(video_real-boot16_start)
video_real:
    movw %cs, %ax
    movw %ax, %ds
    xorw %ax, %ax
    movw %ax, %es
    movw %ax, %ss
    movw %ax, %fs
    movw %ax, %gs
    lidtl %es:BIOS_IDTR
    movb %es:BIOS_PIC, %al
    outb %al, $0x21
    movb %es:BIOS_PIC+1, %al
    outb %al, $0xa1
    xorb %al, %al
    outb %al, $0x70
    cld
    sti
    cmpb $2, %es:VIDEO_STAGE
    je video_text
    call vbe_setup
    jmp enter_protected
video_text:
    call vbe_fail
    jmp enter_protected
.section .note.GNU-stack,"",@progbits
