/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
.text
.globl sigsetjmp
sigsetjmp:
  pushl 8(%esp)
  pushl 8(%esp)
  call p9_sigprepare
  addl $8, %esp
  jmp setjmp
.section .note.GNU-stack,"",@progbits
