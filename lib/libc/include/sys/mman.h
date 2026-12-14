/* SPDX-License-Identifier: ISC */
#ifndef P9_MMAN_H
#define P9_MMAN_H
#define MAP_SHARED 1
#include <p9libc.h>
#define PROT_READ 1
#define PROT_WRITE 2
#define MAP_PRIVATE 2
#define MAP_ANON 0x20
#define MAP_ANONYMOUS MAP_ANON
#define MAP_FAILED ((void *)-1)
void *mmap(void *,size_t,int,int,int,off_t);
int mprotect(void *,size_t,int);
int munmap(void *,size_t);
#endif
