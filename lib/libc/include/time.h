/* SPDX-License-Identifier: ISC */
#ifndef P9_TIME_H
#define P9_TIME_H
#include <p9libc.h>
typedef long time_t;
typedef int clockid_t;
#define CLOCK_MONOTONIC 1
struct timespec {time_t tv_sec;long tv_nsec;};
int clock_gettime(clockid_t,struct timespec *);
int nanosleep(const struct timespec *,struct timespec *);
#endif
