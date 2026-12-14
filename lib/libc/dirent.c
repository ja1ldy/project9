/* SPDX-License-Identifier: ISC */
#include "dirent.h"
#include "stdlib.h"
#include "p9libc.h"
#include "syscall.h"
struct p9_dir {int fd;struct dirent entry;};
DIR *opendir(const char *path){int fd=open(path,O_RDONLY);if(fd<0)return 0;struct stat st;if(fstat(fd,&st)<0){int e=errno;close(fd);errno=e;return 0;}
    if((st.st_mode&0170000)!=0040000){close(fd);errno=ENOTDIR;return 0;}DIR *d=malloc(sizeof(*d));if(!d){close(fd);return 0;}d->fd=fd;return d;}
struct dirent *readdir(DIR *d){if(!d){errno=EINVAL;return 0;}long r=P9_SYS_READDIR;__asm__ volatile("int $0x80":"+a"(r):"D"((long)d->fd),"S"((uintptr_t)&d->entry),"d"(0L):"memory","cc");if(r<0)errno=(int)-r;return r==1?&d->entry:0;}
int closedir(DIR *d){if(!d){errno=EINVAL;return -1;}int r=close(d->fd);free(d);return r;}
int dirfd(DIR *d){if(!d){errno=EINVAL;return -1;}return d->fd;}
