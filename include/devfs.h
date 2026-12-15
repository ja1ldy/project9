/* SPDX-License-Identifier: ISC */
#ifndef P9_DEVFS_H
#define P9_DEVFS_H
#include "storage.h"
enum { DEV_NONE, DEV_DIR, DEV_NULL_NODE, DEV_ZERO_NODE, DEV_CONSOLE_NODE, DEV_TTY_NODE };
#define DEV_DISK_BASE 16u
#define DEV_DISKS 6u
#define DEV_PARTS 133u
void devfs_register_disk(unsigned,const struct blockdev *);
int devfs_volume(unsigned,struct volume *);
unsigned devfs_lookup(const char *);
int devfs_next(uint64_t *,struct fsdent *);
#endif
