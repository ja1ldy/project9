/* SPDX-License-Identifier: ISC */
#ifndef P9_MOUNT_H
#define P9_MOUNT_H
#include "storage.h"
#define VFS_MOUNTS 8u
struct vfs_mount {struct filesystem fs;char path[256];};
struct vfs_namespace {struct filesystem *root;struct vfs_mount mounts[VFS_MOUNTS];};
int vfs_prefix(const char *,const char *);
struct filesystem *vfs_select(struct vfs_namespace *,const char *,const char **);
unsigned vfs_device(const struct vfs_namespace *,const struct filesystem *);
int vfs_resolve(struct vfs_namespace *,const char *,int,struct filesystem **,struct fsnode *);
struct filesystem *vfs_at(struct vfs_namespace *,const char *);
int vfs_mount_add(struct vfs_namespace *,const char *,const struct volume *,int);
int vfs_mount_remove(struct vfs_namespace *,const char *);
int vfs_disk_busy(const struct vfs_namespace *,const struct blockdev *);
int vfs_sync(struct vfs_namespace *);
#endif
