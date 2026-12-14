/* SPDX-License-Identifier: ISC */
#ifndef P9_RESOURCE_H
#define P9_RESOURCE_H
#include <sys/time.h>
typedef uint64_t rlim_t;
#define RLIM_INFINITY UINT64_MAX
#define RLIMIT_CPU 0
#define RLIMIT_FSIZE 1
#define RLIMIT_CORE 2
#define RLIMIT_DATA 3
#define RLIMIT_STACK 4
#define RLIMIT_RSS 5
#define RLIMIT_MEMLOCK 6
#define RLIMIT_NPROC 7
#define RLIMIT_NOFILE 8
#define RUSAGE_SELF 0
#define RUSAGE_CHILDREN (-1)
struct rlimit {rlim_t rlim_cur,rlim_max;};
struct rusage {struct timeval ru_utime,ru_stime;};
int getrlimit(int,struct rlimit *);int setrlimit(int,const struct rlimit *);int getrusage(int,struct rusage *);
#endif
