/* SPDX-License-Identifier: ISC */
#ifndef P9_SH_H
#define P9_SH_H
#include <stddef.h>
#include <stdint.h>
#include "syscall.h"
long p9_call(long,long,long,long);
long p9_write(const void *,size_t);
long p9_read(void *,size_t);
void puts9(const char *);
void number9(uint64_t);
size_t strlen9(const char *);
int equal9(const char *,const char *);
int split9(char *,char **,size_t);
int shell_main(void);
#endif
