/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#ifndef PROJECT9_SETJMP_H
#define PROJECT9_SETJMP_H
typedef unsigned int jmp_buf[6];
int setjmp(jmp_buf) __attribute__((returns_twice));
void longjmp(jmp_buf, int) __attribute__((noreturn));
typedef struct { jmp_buf regs; unsigned int mask; int active, save; } sigjmp_buf[1];
int sigsetjmp(sigjmp_buf, int) __attribute__((returns_twice));
void siglongjmp(sigjmp_buf, int) __attribute__((noreturn));
#endif
