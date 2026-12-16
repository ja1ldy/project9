/* SPDX-License-Identifier: ISC */
#ifndef P9_FFS_TOOLS_H
#define P9_FFS_TOOLS_H
#include "storage.h"
struct ffs_report {uint64_t fragments,inodes,dirs,files,errors;unsigned format;};
/* bounded ffs tool geometry for 8 kib blocks and 1 kib fragments */
#define FFS1_TOOL_MAX_FRAGS UFS_WRITE_MAX_FRAGS
struct ffs_geometry {uint64_t total;uint32_t groups,fpg,ipg,last,cssize,cgsize,sblk,cblk,iblk,dblk,imap,bmap,end;};
int ffs_geometry(uint64_t,unsigned,struct ffs_geometry *);
int ffs_format_progress(const struct volume *,unsigned,uint64_t,uint32_t,void (*)(unsigned,unsigned));
int ffs_format(const struct volume *,unsigned,uint64_t,uint32_t);
int ffs_check(const struct volume *,int,struct ffs_report *);
#endif
