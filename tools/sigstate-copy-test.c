/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "../kernel/posix.c"

extern int puts(const char *);
extern void abort(void) __attribute__((noreturn));
#define CHECK(x) do { if(!(x)){puts("sigstate copy test failed at " #x);abort();} } while(0)

static struct proc p;
static struct p9_sigstate user, saved;
static int operation, restore, badptr, badcopy, calls;

struct proc *myproc(void){return &p;}
int argint(int n,int *v){if(n==0)*v=operation;else if(n==1)*v=restore;else return -1;return 0;}
int argptr(int n,char **data,int size){CHECK(n==2&&size==sizeof(user));if(badptr)return -1;*data=(char*)&user;return 0;}
int argptrwrite(int n,char **data,int size){return argptr(n,data,size);}
int copyin(pde_t *pg,void *dst,uint addr,uint size)
{
  CHECK(pg==p.pgdir && addr==(uint)(uptr)&user && size==sizeof(user));
  if(badcopy)return -1;
  *(struct p9_sigstate*)dst=user;
  return 0;
}
int copyout(pde_t *pg,uint addr,void *src,uint size)
{
  CHECK(pg==p.pgdir && addr==(uint)(uptr)&user && size==sizeof(user));
  if(badcopy)return -1;
  user=*(struct p9_sigstate*)src;
  return 0;
}
int sigstate(int op,int how,struct p9_sigstate *state)
{
  CHECK(state!=&user && op==operation && how==restore);
  calls++;
  if(op==P9_SIGSTATE_RESTORE){
    if(state->active!=0 && state->active!=1)return -P9_EINVAL;
    saved=*state;
  } else *state=saved;
  return 0;
}

int
main(void)
{
  saved.mask=3;saved.active=1;
  operation=P9_SIGSTATE_GET;
  CHECK(sys_sigstate()==0 && user.mask==3 && user.active==1 && calls==1);
  operation=P9_SIGSTATE_PENDING;
  user.mask=8;user.active=0;badcopy=1;
  CHECK(sys_sigstate()==-P9_EFAULT && user.mask==8 && !user.active && calls==2);
  operation=P9_SIGSTATE_RESTORE;restore=1;
  CHECK(sys_sigstate()==-P9_EFAULT && saved.mask==3 && saved.active==1 && calls==2);
  badcopy=0;badptr=1;
  CHECK(sys_sigstate()==-P9_EINVAL && calls==2);
  badptr=0;user.active=2;
  CHECK(sys_sigstate()==-P9_EINVAL && saved.mask==3 && saved.active==1 && calls==3);
  user.active=0;
  CHECK(sys_sigstate()==0 && saved.mask==8 && !saved.active && calls==4);
  operation=99;
  CHECK(sys_sigstate()==-P9_EINVAL && calls==4);
  puts("signal state checked copy and rejected restore tests passed");
  return 0;
}
