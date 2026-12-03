/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "pledge.h"
#include "../fs/sysfile.c"
extern int puts(const char *);
extern void abort(void) __attribute__((noreturn));
#define CHECK(x) do { if(!(x)){puts("network status syscall test failed at " #x);abort();} } while(0)
static struct proc p;
static union {struct ip4config config;struct netinfo info;} user;
static int op, badptr, failout, available, calls, configcalls;
struct proc *myproc(void){return &p;}
int argint(int i,int *out){CHECK(i==0);*out=op;return 0;}
int argptrwrite(int i,char **out,int size){CHECK(i==1 && size==(op==IP4_GET_EM || op==IP4_GET_RE?sizeof user.info:sizeof user.config));if(badptr)return -1;*out=(char*)&user;return 0;}
int argptr(int i,char **out,int size){CHECK(i==1 && size==sizeof user.config);if(badptr)return -1;*out=(char*)&user;return 0;}
int copyin(pde_t *pg,void *dst,uint addr,uint size){CHECK(pg==p.pgdir && addr==(uint)(uptr)&user && size==sizeof user.config);memmove(dst,&user,size);return 0;}
int copyout(pde_t *pg,uint addr,void *src,uint size){CHECK(pg==p.pgdir && src!=&user && addr==(uint)(uptr)&user && size==sizeof user.info);if(failout)return -1;memmove(&user,src,size);return 0;}
int netminorinfo(int minor,struct netinfo *info){CHECK(info!=&user.info && minor==(op==IP4_GET_RE));calls++;if(minor!=available)return -P9_ENODEV;memset(info,0,sizeof *info);info->link=1;info->rx=42;return 0;}
int ip4configure(int cmd,struct ip4config *cfg){(void)cfg;CHECK(cmd==IP4_SET);configcalls++;return 0;}
int main(void){
  p.uid=1000;op=IP4_GET_EM;
  CHECK(!sys_ip4config() && calls==1 && user.info.rx==42);
  op=IP4_GET_RE;CHECK(sys_ip4config()==-P9_ENODEV && calls==2);
  available=1;CHECK(!sys_ip4config() && calls==3 && user.info.link);
  badptr=1;CHECK(sys_ip4config()==-P9_EFAULT && calls==3);
  badptr=0;failout=1;CHECK(sys_ip4config()==-P9_EFAULT && calls==4);
  failout=0;p.pledged=1;p.promises=PROM_STDIO;CHECK(sys_ip4config()==-P9_EACCES && calls==4);
  p.promises=PROM_INET;CHECK(!sys_ip4config() && calls==5);
  op=IP4_SET;CHECK(sys_ip4config()==-P9_EACCES && !configcalls);
  p.pledged=0;CHECK(sys_ip4config()==-P9_EACCES && !configcalls);
  p.uid=0;CHECK(!sys_ip4config() && configcalls==1);
  op=99;CHECK(sys_ip4config()==-P9_EINVAL);
  puts("network status checked copy, unprivileged reads and configuration denial passed");return 0;
}
