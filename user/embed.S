/* SPDX-License-Identifier: ISC */
.section .rodata
.global user_elf_start,user_elf_end
user_elf_start:
.incbin "build/user/init.elf"
user_elf_end:
.section .note.GNU-stack,"",@progbits
.section .rodata
.global shell_elf_start,shell_elf_end
shell_elf_start:
.incbin "build/user/shell.elf"
shell_elf_end:
