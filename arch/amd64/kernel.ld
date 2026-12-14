OUTPUT_FORMAT(elf64-x86-64)
OUTPUT_ARCH(i386:x86-64)
ENTRY(boot16_start)
PHDRS {
    text PT_LOAD FLAGS(5);
    rodata PT_LOAD FLAGS(4);
    data PT_LOAD FLAGS(6);
}
SECTIONS {
    . = 0x10000;
    .text : { KEEP(*(.boot16)) *(.text .text.*) } :text
    . = ALIGN(4096);
    __text_end = .;
    .rodata : { *(.rodata .rodata.*) } :rodata
    . = ALIGN(4096);
    __data_start = .;
    .data : { *(.data .data.*) } :data
    __load_end = .;
    . = 0x100000;
    __bss_start = .;
    .bss : { *(.bss .bss.*) *(COMMON) } :data
    __bss_end = .;
    /DISCARD/ : { *(.eh_frame*) *(.note*) *(.comment*) }
    ASSERT(__load_end <= 0x90000, "kernel exceeds low memory load window")
    ASSERT(__bss_end <= 0x1ff000, "kernel overlaps temporary mapping window")
}
