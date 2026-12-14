/* SPDX-License-Identifier: ISC */
#ifndef P9_DIRENT_H
#define P9_DIRENT_H
#include <stdint.h>
typedef struct p9_dir DIR;
struct dirent {uint32_t d_ino;char d_name[256];};
DIR *opendir(const char *);struct dirent *readdir(DIR *);int closedir(DIR *);int dirfd(DIR *);
#endif
