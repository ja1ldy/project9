/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "../fs/sysfile.c"
extern int puts(const char *);
extern void abort(void) __attribute__((noreturn));
#define CHECK(x) do { if(!(x)){puts("pf syscall test failed at " #x);abort();} } while(0)
static struct proc p;
static struct pf_status user;
static int op, badptr, failin, failout, calls;
struct proc *myproc(void){return &p;}
int argint(int i,int *out){CHECK(i==0);*out=op;return 0;}
int argptrwrite(int i,char **out,int size){CHECK(i==1 && size==sizeof user);if(badptr)return -1;*out=(char*)&user;return 0;}
int copyin(pde_t *pg,void *dst,uint addr,uint size){CHECK(pg==p.pgdir && dst!=&user && addr==(uint)(uptr)&user && size==sizeof user);if(failin)return -1;memmove(dst,&user,size);return 0;}
int copyout(pde_t *pg,uint addr,void *src,uint size){CHECK(pg==p.pgdir && src!=&user && addr==(uint)(uptr)&user && size==sizeof user);if(failout)return -1;memmove(&user,src,size);return 0;}
int pfconfigure(int cmd,struct pf_status *status){CHECK(status!=&user && cmd==op);calls++;if(cmd==PF_SET && status->config.version!=PF_VERSION)return -P9_EINVAL;memset(status,0,sizeof *status);status->config.version=PF_VERSION;status->config.enabled=1;return 0;}
int main(void){
  p.uid=1;CHECK(sys_pfctl()==-P9_EPERM && !calls);
  p.uid=0;op=99;CHECK(sys_pfctl()==-P9_EINVAL && !calls);
  op=PF_SET;badptr=1;CHECK(sys_pfctl()==-P9_EFAULT && !calls);
  badptr=0;failin=1;CHECK(sys_pfctl()==-P9_EFAULT && !calls);
  failin=0;CHECK(sys_pfctl()==-P9_EINVAL && calls==1);
  user.config.version=PF_VERSION;CHECK(!sys_pfctl() && calls==2 && user.config.enabled);
  op=PF_GET;failout=1;CHECK(sys_pfctl()==-P9_EFAULT && calls==3);
  failout=0;CHECK(!sys_pfctl() && calls==4 && user.config.version==PF_VERSION);
  puts("firewall syscall privilege and checked-copy tests passed");return 0;
}
