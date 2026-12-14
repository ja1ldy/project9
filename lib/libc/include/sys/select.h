/* SPDX-License-Identifier: ISC */
#ifndef P9_SELECT_H
#define P9_SELECT_H
#include <p9libc.h>
#define FD_SETSIZE 16
typedef struct {unsigned bits;} fd_set;
struct timeval {long tv_sec,tv_usec;};
static inline void FD_ZERO(fd_set *s){s->bits=0;}
static inline void FD_SET(int n,fd_set *s){if(n>=0 && n<FD_SETSIZE)s->bits|=1u<<n;}
static inline void FD_CLR(int n,fd_set *s){if(n>=0 && n<FD_SETSIZE)s->bits&=~(1u<<n);}
static inline int FD_ISSET(int n,const fd_set *s){return n>=0 && n<FD_SETSIZE && !!(s->bits&(1u<<n));}
int select(int,fd_set *,fd_set *,fd_set *,struct timeval *);
#endif
