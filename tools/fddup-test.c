/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "../fs/sysfile.c"
#include "pledge.h"
extern int puts(const char *);
extern void abort(void) __attribute__((noreturn));
#define CHECK(x) do { if(!(x)){puts("fddup test failed at " #x);abort();} } while(0)
static struct proc p;
static struct file file;
static int args[3], allocated, fail, family;
int localfamily(struct local *s){CHECK(s==file.local);return family;}
static char page[PGSIZE] __attribute__((aligned(PGSIZE)));
struct proc *myproc(void){return &p;}
int argint(int n,int *v){if(n<0||n>=3)return -1;*v=args[n];return 0;}
struct file *filedup(struct file *f){f->ref++;return f;}
void fileclose(struct file *f){f->ref--;}
char *kalloc(void){if(fail)return 0;CHECK(!allocated);allocated=1;return page;}
void kfree(char *v){CHECK(v==page&&allocated);allocated=0;}
int main(void)
{
  fdinit(&p);p.ofile[0]=&file;file.ref=1;
  CHECK(p.fdcap==FD_INLINE&&!allocated);
  args[0]=0;args[1]=F_DUPFD;args[2]=40;
  fail=1;CHECK(sys_fcntl()==-P9_ENOMEM&&file.ref==1&&p.fdcap==FD_INLINE&&!allocated);
  args[1]=40;CHECK(sys_dup2()==-P9_ENOMEM&&file.ref==1);
  fail=0;args[1]=F_DUPFD;
  CHECK(sys_fcntl()==40&&p.ofile[40]==&file&&file.ref==2&&allocated&&p.fdcap==NOFILE);
  CHECK(p.ofile[0]==&file&&!p.ofile[39]);
  args[1]=F_DUPFD_CLOEXEC;CHECK(sys_fcntl()==41&&file.ref==3&&(p.closeexec[1]&(1U<<9)));
  p.fdsoft=42;CHECK(sys_fcntl()==-P9_EMFILE&&file.ref==3);
  args[2]=42;CHECK(sys_fcntl()==-P9_EINVAL);
  args[2]=-1;CHECK(sys_fcntl()==-P9_EINVAL);
  args[0]=2;CHECK(sys_fcntl()==-P9_EBADF);
  args[0]=0;args[1]=42;CHECK(sys_dup2()==-P9_EBADF);
  args[1]=41;CHECK(sys_dup2()==41&&file.ref==3&&!(p.closeexec[1]&(1U<<9)));
  p.fdsoft=1;CHECK(sys_dup()==-P9_EMFILE);
  args[0]=40;args[1]=40;CHECK(sys_dup2()==40&&file.ref==3);
  args[0]=41;args[1]=F_SETFD;args[2]=FD_CLOEXEC;CHECK(sys_fcntl()==0);
  args[1]=F_GETFD;CHECK(sys_fcntl()==FD_CLOEXEC);
  fileclose(p.ofile[0]);fileclose(p.ofile[40]);fileclose(p.ofile[41]);
  fdfree(&p);CHECK(!allocated&&p.fdcap==FD_INLINE&&!p.ofile[0]&&!p.closeexec[1]&&!file.ref);
  p.pledged=1;p.promises=PROM_INET;
  file.type=FD_UDP;CHECK(socketpledge(&file,SYS_connect)==0);
  p.promises=PROM_UNIX;CHECK(socketpledge(&file,SYS_connect)==-P9_EACCES);
  file.type=FD_LOCAL;family=AF_INET;CHECK(socketpledge(&file,SYS_accept)==-P9_EACCES);
  family=AF_UNIX;CHECK(socketpledge(&file,SYS_accept)==0);
  CHECK(socketpledge(&file,SYS_bind)==-P9_EACCES);
  p.promises|=PROM_CPATH;CHECK(socketpledge(&file,SYS_bind)==0);
  CHECK(socketpledge(&file,SYS_connect)==-P9_EACCES);
  p.promises|=PROM_RPATH;CHECK(socketpledge(&file,SYS_connect)==0);
  file.type=FD_PIPE;CHECK(socketpledge(&file,SYS_connect)==-P9_ENOTSOCK);
  p.pledged=0;CHECK(socketpledge(&file,SYS_connect)==0);
  puts("socket descriptor family and Unix pathname gates passed");
  puts("descriptor growth failure limits reference counts and close on exec tests passed");return 0;
}
