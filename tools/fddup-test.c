/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "../fs/sysfile.c"
extern int puts(const char *);
extern void abort(void) __attribute__((noreturn));
#define CHECK(x) do { if(!(x)){puts("fddup test failed at " #x);abort();} } while(0)
static struct proc p;
static struct file file;
static int args[3];
struct proc *myproc(void){return &p;}
int argint(int n,int *v){if(n<0||n>=3)return -1;*v=args[n];return 0;}
struct file *filedup(struct file *f){f->ref++;return f;}
void fileclose(struct file *f){f->ref--;}
int main(void)
{
  p.fdsoft=p.fdhard=NOFILE;p.ofile[0]=&file;file.ref=1;
  p.closeexec=~0U;
  args[0]=0;args[1]=F_DUPFD;args[2]=10;
  CHECK(sys_fcntl()==10&&p.ofile[10]==&file&&file.ref==2&&!(p.closeexec&(1U<<10)));
  args[1]=F_DUPFD_CLOEXEC;CHECK(sys_fcntl()==11&&file.ref==3&&(p.closeexec&(1U<<11)));
  p.fdsoft=12;CHECK(sys_fcntl()==-P9_EMFILE&&file.ref==3);
  args[2]=12;CHECK(sys_fcntl()==-P9_EINVAL);
  args[2]=-1;CHECK(sys_fcntl()==-P9_EINVAL);
  args[0]=2;CHECK(sys_fcntl()==-P9_EBADF);
  args[0]=0;args[1]=12;CHECK(sys_dup2()==-P9_EBADF);
  args[1]=11;CHECK(sys_dup2()==11&&file.ref==3&&!(p.closeexec&(1U<<11)));
  p.fdsoft=1;CHECK(sys_dup()==-P9_EMFILE);
  puts("descriptor duplication bounds limits reference counts and close on exec tests passed");return 0;
}
