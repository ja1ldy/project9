/* SPDX-License-Identifier: ISC */
#ifndef P9_IOCTL_H
#define P9_IOCTL_H
#define FIONREAD 0x541b
#define P9_DIOCGINFO 0x503901u
#include <stdint.h>
struct p9_disk_geometry {uint64_t sectors,first;uint32_t sector_size,writable,mounted,reserved;};
#include <p9tty.h>
int ioctl(int,unsigned long,...);
#endif
