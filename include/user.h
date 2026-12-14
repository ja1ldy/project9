/* SPDX-License-Identifier: ISC */
#ifndef P9_USER_H
#define P9_USER_H
#include <stdint.h>
#include <stddef.h>
#define USER_BASE UINT64_C(0x40000000)
#define USER_TOP  UINT64_C(0x40200000)
#define USER_STACK (USER_TOP-8192)
#define USER_LIMIT (USER_STACK-4096)
#define USER_MAP_BASE (USER_BASE+UINT64_C(0x100000))
#define USER_SEG_MAX 8u
#define USER_PAGE_MAX 48u
struct user_segment {uint64_t va, offset, filesz, memsz; uint32_t flags;};
struct user_image {uint64_t entry; unsigned count; struct user_segment seg[USER_SEG_MAX];};
int elf_user_parse(const void *, size_t, struct user_image *);
#endif
