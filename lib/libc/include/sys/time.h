/* SPDX-License-Identifier: ISC */
#ifndef P9_SYS_TIME_H
#define P9_SYS_TIME_H
#include <sys/select.h>
#include <time.h>
int gettimeofday(struct timeval *,void *);
#define timeradd(a,b,r) do { (r)->tv_sec=(a)->tv_sec+(b)->tv_sec; (r)->tv_usec=(a)->tv_usec+(b)->tv_usec; if((r)->tv_usec>=1000000){++(r)->tv_sec;(r)->tv_usec-=1000000;} } while(0)
#define timersub(a,b,r) do { (r)->tv_sec=(a)->tv_sec-(b)->tv_sec; (r)->tv_usec=(a)->tv_usec-(b)->tv_usec; if((r)->tv_usec<0){--(r)->tv_sec;(r)->tv_usec+=1000000;} } while(0)
#define timespeccmp(a,b,op) (((a)->tv_sec==(b)->tv_sec)?((a)->tv_nsec op (b)->tv_nsec):((a)->tv_sec op (b)->tv_sec))
#endif
