/* SPDX-License-Identifier: ISC */
#ifndef P9_SYSCALL_H
#define P9_SYSCALL_H
#include <stdint.h>
#define P9_SYS_EXIT 0
#define P9_SYS_GETPID 1
#define P9_SYS_WRITE 2
#define P9_SYS_READ 3
#define P9_SYS_UPTIME 4
#define P9_SYS_MEMINFO 5
#define P9_SYS_ISATTY 6
#define P9_SYS_BOOTMODE 7
#define P9_SYS_OPEN 8
#define P9_SYS_CLOSE 9
#define P9_SYS_LSEEK 10
#define P9_SYS_READDIR 11
#define P9_SYS_FSTAT 12
#define P9_SYS_RUN 13
#define P9_SYS_CHDIR 14
#define P9_SYS_GETCWD 15
#define P9_SYS_DUP 16
#define P9_SYS_DUP2 17
struct p9_stat {uint64_t size;uint32_t mode,ino;};
struct p9_dirent {uint32_t ino;char name[256];};
struct p9_meminfo { uint64_t total, available; };
#endif
