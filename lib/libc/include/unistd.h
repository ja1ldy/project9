/* SPDX-License-Identifier: ISC */
#ifndef P9_UNISTD_H
#define P9_UNISTD_H
#include <p9libc.h>
extern char **environ;
extern char *optarg;extern int optind,opterr,optopt,optreset;
int getopt(int,char *const [],const char *);
#define F_OK 0
#define X_OK 1
#define W_OK 2
#define R_OK 4
int access(const char *,int);
unsigned alarm(unsigned);
#endif
