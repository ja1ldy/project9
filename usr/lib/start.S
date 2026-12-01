/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include "syscall.h"
#include "traps.h"

.text
.globl _start
_start:
  testl %edx, %edx
  jz 1f
  movl %edx, __stack_chk_guard
1:
  movl %esp, %ecx
  movl 12(%ecx), %eax
  movl %eax, environ
  andl $-16, %esp
  subl $4, %esp
  pushl %eax
  pushl 8(%ecx)
  pushl 4(%ecx)
  call main
  movl %eax, (%esp)
  call exitstatus
  ud2

.globl __stack_chk_fail
.globl __stack_chk_fail_local
__stack_chk_fail:
__stack_chk_fail_local:
  pushl $134
  pushl $0
  movl $SYS_exitstatus, %eax
  int $T_SYSCALL
  ud2

.data
.align 4
.globl __stack_chk_guard
__stack_chk_guard:
  .long 0x000aff00
.section .note.GNU-stack,"",@progbits
