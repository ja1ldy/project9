/* SPDX-License-Identifier: ISC */
#ifndef P9_FFS_TOOLS_H
#define P9_FFS_TOOLS_H
#include "storage.h"
struct ffs_report {uint64_t fragments,inodes,dirs,files,errors;unsigned format;};
/* these tools currently support the project9 bounded geometry */
int ffs_format(const struct volume *,unsigned,uint64_t,uint32_t);
int ffs_check(const struct volume *,int,struct ffs_report *);
#endif
