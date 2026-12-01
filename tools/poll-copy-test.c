/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "../kernel/posix.c"
#include "sleeplock.h"
#include "file.h"

extern int puts(const char *);
extern void abort(void) __attribute__((noreturn));
#define CHECK(x) do { if(!(x)){puts("poll copy test failed at " #x);abort();} } while(0)

static struct proc p;
static struct file file;
static struct pollfd user[FD_SETSIZE], page[FD_SETSIZE];
static int n, timeout, allocated, failalloc, failin, failout, badptr, sleeping, ready, copies;
struct spinlock tickslock;
uint ticks;

struct proc *myproc(void){return &p;}
int argint(int i,int *out){if(i==1)*out=n;else if(i==2)*out=timeout;else return -1;return 0;}
int argptrwrite(int i,char **out,int size){CHECK(i==0&&size==n*sizeof(*user));if(badptr)return -1;*out=(char*)user;return 0;}
char *kalloc(void){CHECK(!allocated);if(failalloc)return 0;allocated=1;return (char*)page;}
void kfree(char *addr){CHECK(allocated&&addr==(char*)page);allocated=0;}
void acquire(struct spinlock *lk){CHECK(lk==&tickslock&&!lk->locked);lk->locked=1;}
void release(struct spinlock *lk){CHECK(lk==&tickslock&&lk->locked);lk->locked=0;}
int filepoll(struct file *f,int events){CHECK(f==&file&&events==POLLIN);return ready?POLLIN:0;}
int sleepintr(void *chan,struct spinlock *lk){CHECK(chan&&lk==&tickslock&&lk->locked);sleeping++;return -1;}
int copyin(pde_t *pg,void *dst,uint addr,uint size)
{
  CHECK(pg==p.pgdir&&dst!=user&&addr==(uint)(uptr)user&&size==n*sizeof(*user));
  if(failin)return -1;
  memmove(dst,user,size);
  return 0;
}
int copyout(pde_t *pg,uint addr,void *src,uint size)
{
  CHECK(pg==p.pgdir&&src!=user&&addr==(uint)(uptr)user&&size==n*sizeof(*user));
  if(failout)return -1;
  copies++;
  memmove(user,src,size);
  return 0;
}

int
main(void)
{
  p.ofile=p.fdinline;p.fdcap=1;p.ofile[0]=&file;
  n=1;user[0]=(struct pollfd){0,POLLIN,0};ready=1;
  CHECK(sys_poll()==1&&user[0].revents==POLLIN&&!allocated&&copies==1);
  n=FD_SETSIZE;
  for(int i=0;i<n;i++)user[i]=(struct pollfd){-1,POLLIN,99};
  user[0].fd=0;user[n-1].fd=1;
  CHECK(sys_poll()==2&&user[0].revents==POLLIN&&user[1].revents==0&&user[n-1].revents==POLLNVAL&&!allocated&&copies==2);
  user[0].revents=99;failalloc=1;
  CHECK(sys_poll()==-P9_ENOMEM&&!allocated&&user[0].revents==99&&copies==2);
  failalloc=0;failin=1;
  CHECK(sys_poll()==-P9_EFAULT&&!allocated&&user[0].revents==99&&copies==2);
  failin=0;failout=1;
  CHECK(sys_poll()==-P9_EFAULT&&!allocated&&user[0].revents==99&&copies==2);
  failout=0;badptr=1;
  CHECK(sys_poll()==-P9_EINVAL&&!allocated&&copies==2);
  badptr=0;ready=0;user[n-1].fd=-1;timeout=-1;
  CHECK(sys_poll()==-P9_EINTR&&!allocated&&sleeping==1&&user[0].revents==99&&copies==2);
  n=0;timeout=0;
  CHECK(sys_poll()==0&&!allocated&&copies==2);
  n=FD_SETSIZE+1;
  CHECK(sys_poll()==-P9_EINVAL&&!allocated&&copies==2);
  puts("poll snapshot inline and page allocation copy failure interruption and cleanup tests passed");
  return 0;
}
