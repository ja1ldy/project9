/* SPDX-License-Identifier: ISC */
#ifndef P9_SYS_STAT_H
#define P9_SYS_STAT_H
#include <p9libc.h>
mode_t umask(mode_t);
#define S_IFMT 0170000u
#define S_IFREG 0100000u
#define S_IFDIR 0040000u
#define S_IFCHR 0020000u
#define S_IFBLK 0060000u
#define S_IFIFO 0010000u
#define S_IFLNK 0120000u
#define S_IFSOCK 0140000u
#define S_ISREG(m) (((m)&S_IFMT)==S_IFREG)
#define S_ISDIR(m) (((m)&S_IFMT)==S_IFDIR)
#define S_ISCHR(m) (((m)&S_IFMT)==S_IFCHR)
#define S_ISBLK(m) (((m)&S_IFMT)==S_IFBLK)
#define S_ISFIFO(m) (((m)&S_IFMT)==S_IFIFO)
#define S_ISLNK(m) (((m)&S_IFMT)==S_IFLNK)
#define S_ISSOCK(m) (((m)&S_IFMT)==S_IFSOCK)
#define S_ISUID 04000u
#define S_ISGID 02000u
#define S_ISVTX 01000u
#define S_IRUSR 0400u
#define S_IWUSR 0200u
#define S_IRGRP 0040u
#define S_IWGRP 0020u
#define S_IROTH 0004u
#define S_IWOTH 0002u
#define S_IXUSR 0100u
#define S_IXGRP 0010u
#define S_IXOTH 0001u
#define S_IRWXU 0700u
#define S_IRWXG 0070u
#define S_IRWXO 0007u
#endif
