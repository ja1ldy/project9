/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include <errno.h>
#include <stdint.h>
#include <signal.h>
#include <unistd.h>

extern int p9_result(int, int);
extern int send_signal(int, int), sigmask(int, unsigned);
extern int sigaction2(int, unsigned, void (*)(void), unsigned, unsigned *);

extern int sigreturn(void);

static void
p9_sigtramp(void)
{
  sigreturn();
  _exit(1);
}

int
sigaction(int sig, const struct sigaction *action, struct sigaction *old)
{
  unsigned mask = 0;
  int handler;

  if(action && ((action->sa_flags & ~SA_RESTART) || action->sa_handler == SIG_ERR))
    return p9_result(-1, EINVAL);
  if(action){
    mask = action->sa_mask & ((1U << NSIG) - 2);
    if(action->sa_flags & SA_RESTART)
      mask |= P9_SA_RESTART;
  }
  handler = p9_result(sigaction2(sig, action ? (uintptr_t)action->sa_handler : ~0U,
                                p9_sigtramp, mask, &mask), EINVAL);
  if(handler < 0)
    return -1;
  if(old)
    *old = (struct sigaction){ (void (*)(int))(uintptr_t)handler, mask & ~P9_SA_RESTART,
                              mask & P9_SA_RESTART ? SA_RESTART : 0 };
  return 0;
}

void (*
signal(int sig, void (*handler)(int)))(int)
{
  struct sigaction action = { .sa_handler = handler }, old = {0};
  return sigaction(sig, &action, &old) < 0 ? SIG_ERR : old.sa_handler;
}

int
sigprocmask(int how, const sigset_t *set, sigset_t *old)
{
  int mask;

  if(set && (how < SIG_BLOCK || how > SIG_SETMASK))
    return p9_result(-1, EINVAL);
  mask = p9_result(sigmask(set ? how : -1, set ? *set : 0), EINVAL);
  if(mask < 0)
    return -1;
  if(old)
    *old = mask;
  return 0;
}

int sigemptyset(sigset_t *set) { *set = 0; return 0; }
int sigfillset(sigset_t *set) { *set = (1U << NSIG) - 2; return 0; }

static int valid(int sig) { return sig > 0 && sig < NSIG; }

int
sigaddset(sigset_t *set, int sig)
{
  if(!valid(sig))
    return p9_result(-1, EINVAL);
  *set |= 1U << sig;
  return 0;
}

int
sigdelset(sigset_t *set, int sig)
{
  if(!valid(sig))
    return p9_result(-1, EINVAL);
  *set &= ~(1U << sig);
  return 0;
}

int sigismember(const sigset_t *set, int sig) { return valid(sig) ? !!(*set & (1U<<sig)) : p9_result(-1, EINVAL); }
int kill(pid_t pid, int sig) { return p9_result(send_signal(pid, sig), EPERM); }
int raise(int sig) { return kill(getpid(), sig); }

extern int raw_sigsuspend(unsigned) __asm__("sigsuspend");
int sigsuspend(const sigset_t *set)
{
  if(!set) return p9_result(-1, EFAULT);
  return p9_result(raw_sigsuspend(*set), EINTR);
}
int killpg(pid_t group, int sig)
{
  if(group < 0) return p9_result(-1, EINVAL);
  if(group == 1) return p9_result(-1, ESRCH);
  return kill(-group, sig);
}
char *strsignal(int sig)
{
  switch(sig){
  case 0: return "Signal 0";
  case SIGHUP: return "Hangup";
  case SIGINT: return "Interrupt";
  case SIGQUIT: return "Quit";
  case SIGABRT: return "Abort";
  case SIGKILL: return "Killed";
  case SIGUSR1: return "User signal 1";
  case SIGUSR2: return "User signal 2";
  case SIGSEGV: return "Segmentation fault";
  case SIGPIPE: return "Broken pipe";
  case SIGALRM: return "Alarm clock";
  case SIGTERM: return "Terminated";
  case SIGCHLD: return "Child exited";
  case SIGCONT: return "Continued";
  case SIGSTOP: return "Stopped";
  case SIGTSTP: return "Suspended";
  case SIGTTIN: return "Stopped (tty input)";
  case SIGTTOU: return "Stopped (tty output)";
  case SIGWINCH: return "Window size changed";
  default: return "Unknown signal";
  }
}
