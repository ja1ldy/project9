/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "../kernel/posix.c"
extern int puts(const char *);
extern void abort(void) __attribute__((noreturn));
#define CHECK(x) do { if(!(x)){puts("resource test failed at " #x);abort();} } while(0)
static struct proc proc;
static struct p9_rlimit limit;
static int resource=P9_RLIMIT_NOFILE, setting, badptr;
struct proc *myproc(void){return &proc;}
int argint(int n,int *v){if(n==0)*v=resource;else if(n==1)*v=setting;else return -1;return 0;}
int argptr(int n,char **p,int size){CHECK(n==2&&size==sizeof limit);if(badptr)return -1;*p=(char*)&limit;return 0;}
int argptrwrite(int n,char **p,int size){return argptr(n,p,size);}
int main(void)
{
  proc.fdsoft=proc.fdhard=NOFILE;proc.uid=1000;
  CHECK(sys_rlimit()==0&&limit.cur==NOFILE&&limit.max==NOFILE);
  setting=1;limit.cur=4;limit.max=8;CHECK(sys_rlimit()==0&&proc.fdsoft==4&&proc.fdhard==8);
  limit.cur=9;limit.max=8;CHECK(sys_rlimit()==-P9_EINVAL&&proc.fdsoft==4);
  limit.cur=4;limit.max=NOFILE;CHECK(sys_rlimit()==-P9_EPERM&&proc.fdhard==8);
  proc.uid=0;CHECK(sys_rlimit()==0&&proc.fdhard==NOFILE);
  limit.max=NOFILE+1;CHECK(sys_rlimit()==-P9_EINVAL);
  setting=0;badptr=1;CHECK(sys_rlimit()==-P9_EFAULT);
  badptr=0;resource=-1;CHECK(sys_rlimit()==-P9_EINVAL);
  puts("resource limit read write bounds permissions and pointer tests passed");return 0;
}
