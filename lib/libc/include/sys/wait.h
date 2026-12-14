/* SPDX-License-Identifier: ISC */
#ifndef P9_SYS_WAIT_H
#define P9_SYS_WAIT_H
#include <p9libc.h>
static inline pid_t wait(int *s){return waitpid(-1,s,0);}
#endif
