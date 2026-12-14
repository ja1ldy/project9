/* SPDX-License-Identifier: ISC */
#ifndef P9_SIGNAL_ABI_H
#define P9_SIGNAL_ABI_H
#include <stdint.h>
#define SIGHUP 1
#define SIGINT 2
#define SIGQUIT 3
#define SIGILL 4
#define SIGABRT 6
#define SIGFPE 8
#define SIGKILL 9
#define SIGSEGV 11
#define SIGPIPE 13
#define SIGALRM 14
#define SIGTERM 15
#define SIGUSR1 10
#define SIGUSR2 12
#define SIGCHLD 17
#define SIGCONT 18
#define SIGSTOP 19
#define SIGTSTP 20
#define SIGTTIN 21
#define SIGTTOU 22
#define SIGWINCH 28
#define NSIG 32
#define SIG_BLOCK 0
#define SIG_UNBLOCK 1
#define SIG_SETMASK 2
#define SA_RESTART 1u
#define SA_NOCLDSTOP 2u
#define P9_SIGBIT(s) (UINT32_C(1)<<((s)-1))
#define P9_SIGUNMASKABLE (P9_SIGBIT(SIGKILL)|P9_SIGBIT(SIGSTOP))
struct p9_sigaction {uint64_t handler,restorer;uint32_t mask,flags;};
#endif
