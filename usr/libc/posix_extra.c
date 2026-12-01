/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include <errno.h>
#include <setjmp.h>
#include <signal.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <project9/p9abi.h>
#include <project9/param.h>
extern int pgroup(int,int,int), sigstate(int,int,struct p9_sigstate *);
extern int p9_result(int,int);

pid_t getpgid(pid_t pid) { return p9_result(pgroup(P9_PG_GET,pid,0),ESRCH); }
pid_t getpgrp(void) { return getpgid(0); }
pid_t getsid(pid_t pid) { return p9_result(pgroup(P9_SID_GET,pid,0),ESRCH); }
int setpgid(pid_t pid,pid_t group) { return p9_result(pgroup(P9_PG_SET,pid,group),EPERM); }
int sigpending(sigset_t *set)
{
  struct p9_sigstate s;
  if(!set){ errno=EFAULT; return -1; }
  if(p9_result(sigstate(P9_SIGSTATE_PENDING,0,&s),EINVAL)<0) return -1;
  *set=s.mask;
  return 0;
}
void p9_sigprepare(sigjmp_buf env,int save)
{
  struct p9_sigstate s;
  if(sigstate(P9_SIGSTATE_GET,0,&s)<0) abort();
  env->mask=s.mask; env->active=s.active; env->save=!!save;
}
void siglongjmp(sigjmp_buf env,int value)
{
  struct p9_sigstate s={env->mask,env->active};
  if(sigstate(P9_SIGSTATE_RESTORE,env->save,&s)<0) abort();
  longjmp(env->regs,value);
}
int execv(const char *path,char *const argv[]) { return execve(path,argv,environ); }
static int execargs(const char *path,const char *arg,va_list ap,int search)
{
  char *args[MAXARG];
  unsigned n=0;
  while(arg){
    if(n==MAXARG-1){ errno=E2BIG; return -1; }
    args[n++]=(char*)arg;
    arg=va_arg(ap,const char *);
  }
  args[n]=0;
  return search?execvp(path,args):execv(path,args);
}
int execl(const char *path,const char *arg,...)
{
  va_list ap; va_start(ap,arg); int rc=execargs(path,arg,ap,0); va_end(ap); return rc;
}
int execlp(const char *path,const char *arg,...)
{
  va_list ap; va_start(ap,arg); int rc=execargs(path,arg,ap,1); va_end(ap); return rc;
}

