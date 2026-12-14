/* SPDX-License-Identifier: ISC */
#ifndef P9_SETJMP_H
#define P9_SETJMP_H
#include <stdint.h>
typedef uint64_t jmp_buf[8];
int setjmp(jmp_buf) __attribute__((returns_twice));
_Noreturn void longjmp(jmp_buf,int);
typedef uint64_t sigjmp_buf[10];
int sigsetjmp(sigjmp_buf,int) __attribute__((returns_twice));
_Noreturn void siglongjmp(sigjmp_buf,int);
#endif
