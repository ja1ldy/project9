/* SPDX-License-Identifier: ISC */
#ifndef P9_STDIO_H
#define P9_STDIO_H
#include <stddef.h>
#include <stdarg.h>
#define EOF (-1)
int putchar(int);
int getchar(void);
int puts(const char *);
int snprintf(char *restrict,size_t,const char *restrict,...);
int vsnprintf(char *restrict,size_t,const char *restrict,va_list);
int printf(const char *,...);
int vprintf(const char *,va_list);
#endif
