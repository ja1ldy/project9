/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#ifndef P9_LIBC_SYS_RESOURCE_H
#define P9_LIBC_SYS_RESOURCE_H
#include <project9/p9abi.h>
typedef unsigned int rlim_t;
#define RLIM_INFINITY ((rlim_t)~0U)
#define RLIMIT_NOFILE P9_RLIMIT_NOFILE
#define RLIMIT_CPU 2
#define RLIMIT_FSIZE 3
#define RLIMIT_CORE 4
#define RLIMIT_RSS 5
#define RLIMIT_MEMLOCK 6
#define RLIMIT_NPROC P9_RLIMIT_NPROC
#define RLIMIT_DATA 8
#define RLIMIT_STACK 9
#define RUSAGE_SELF 0
#define RUSAGE_CHILDREN (-1)
struct rusage { struct timeval ru_utime, ru_stime; };
int getrusage(int, struct rusage *);
struct rlimit { rlim_t rlim_cur, rlim_max; };
int getrlimit(int, struct rlimit *);
int setrlimit(int, const struct rlimit *);
#endif
