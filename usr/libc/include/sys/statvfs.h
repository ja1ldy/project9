/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#ifndef P9_LIBC_SYS_STATVFS_H
#define P9_LIBC_SYS_STATVFS_H
#include <sys/types.h>

typedef unsigned long fsblkcnt_t;
typedef unsigned long fsfilcnt_t;
#define ST_RDONLY 1UL
#define ST_NOSUID 2UL
#define ST_NODEV 4UL
#define ST_NOEXEC 8UL
struct statvfs {
  unsigned long f_bsize, f_frsize;
  fsblkcnt_t f_blocks, f_bfree, f_bavail;
  fsfilcnt_t f_files, f_ffree, f_favail;
  unsigned long f_fsid, f_flag, f_namemax;
};
int statvfs(const char *, struct statvfs *) __asm__("p9_statvfs");
int fstatvfs(int, struct statvfs *) __asm__("p9_fstatvfs");
#endif
