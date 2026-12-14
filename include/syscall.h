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
struct p9_meminfo { uint64_t total, available; };
#endif
