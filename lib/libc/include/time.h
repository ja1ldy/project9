/* SPDX-License-Identifier: ISC */
#ifndef P9_TIME_H
#define P9_TIME_H
char *ctime(const long *);
#include <p9libc.h>
typedef long time_t;
typedef int clockid_t;
struct tm {int tm_sec,tm_min,tm_hour,tm_mday,tm_mon,tm_year,tm_wday,tm_yday,tm_isdst;};
struct tm *gmtime(const time_t *);struct tm *localtime(const time_t *);struct tm *gmtime_r(const time_t *,struct tm *);struct tm *localtime_r(const time_t *,struct tm *);
size_t strftime(char *,size_t,const char *,const struct tm *);
#define CLOCK_REALTIME 0
#define CLOCK_MONOTONIC 1
time_t time(time_t *);
struct timespec {time_t tv_sec;long tv_nsec;};
int clock_gettime(clockid_t,struct timespec *);
int nanosleep(const struct timespec *,struct timespec *);
#endif
