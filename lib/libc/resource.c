/* SPDX-License-Identifier: ISC */
#include <sys/resource.h>
#include "syscall.h"
#include "user.h"
extern long p9_usage_ns(int);
int getrusage(int who,struct rusage *r){if(!r||(who!=RUSAGE_SELF&&who!=RUSAGE_CHILDREN)){errno=EINVAL;return -1;}long n=p9_usage_ns(who==RUSAGE_CHILDREN);if(n<0)return -1;*r=(struct rusage){{n/1000000000,n%1000000000/1000},{0,0}};return 0;}
/* Fixed platform ceilings, not mutable POSIX limits. */
int getrlimit(int which,struct rlimit *r){if(!r||which<0||which>RLIMIT_NOFILE){errno=EINVAL;return -1;}static const rlim_t v[]={RLIM_INFINITY,RLIM_INFINITY,0,USER_PAGE_MAX*4096UL,USER_STACK_PAGES*4096UL,USER_PAGE_MAX*4096UL,0,P9_PROC_MAX,32};r->rlim_cur=r->rlim_max=v[which];return 0;}
int setrlimit(int which,const struct rlimit *r){struct rlimit old;if(getrlimit(which,&old)<0||!r)return -1;if(r->rlim_cur==old.rlim_cur&&r->rlim_max==old.rlim_max)return 0;errno=ENOTSUP;return -1;}
time_t time(time_t *p){struct timespec t;if(clock_gettime(CLOCK_REALTIME,&t)<0)return (time_t)-1;if(p)*p=t.tv_sec;return t.tv_sec;}
int gettimeofday(struct timeval *p,void *tz){struct timespec t;if(tz||!p){errno=EINVAL;return -1;}if(clock_gettime(CLOCK_REALTIME,&t)<0)return -1;p->tv_sec=t.tv_sec;p->tv_usec=t.tv_nsec/1000;return 0;}
