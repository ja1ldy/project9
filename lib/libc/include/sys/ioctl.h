/* SPDX-License-Identifier: ISC */
#ifndef P9_IOCTL_H
#define P9_IOCTL_H
#define FIONREAD 0x541b
#include <p9tty.h>
int ioctl(int,unsigned long,...);
#endif
