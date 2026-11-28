/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#ifndef P9_LIBC_SYS_RESOURCE_H
#define P9_LIBC_SYS_RESOURCE_H
#include <project9/p9abi.h>
typedef unsigned int rlim_t;
#define RLIM_INFINITY ((rlim_t)~0U)
#define RLIMIT_NOFILE P9_RLIMIT_NOFILE
struct rlimit { rlim_t rlim_cur, rlim_max; };
int getrlimit(int, struct rlimit *);
int setrlimit(int, const struct rlimit *);
#endif
