/* SPDX-License-Identifier: ISC */
#ifndef P9_SIGNAL_H
#define P9_SIGNAL_H
#include <p9libc.h>
#include <p9signal.h>
typedef int sig_atomic_t;
typedef uint32_t sigset_t;
typedef void (*sighandler_t)(int);
#define SIG_DFL ((sighandler_t)0)
#define SIG_IGN ((sighandler_t)1)
#define SIG_ERR ((sighandler_t)-1)
struct sigaction {sighandler_t sa_handler;sigset_t sa_mask;int sa_flags;};
int sigaction(int,const struct sigaction *,struct sigaction *);
int sigprocmask(int,const sigset_t *,sigset_t *);
int sigpending(sigset_t *);
int sigsuspend(const sigset_t *);
int sigemptyset(sigset_t *);
int sigfillset(sigset_t *);
int sigaddset(sigset_t *,int);
int sigdelset(sigset_t *,int);
int sigismember(const sigset_t *,int);
sighandler_t signal(int,sighandler_t);
int raise(int);
int killpg(pid_t,int);
#endif
