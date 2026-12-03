/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "../kernel/posix.c"
extern int puts(const char *);
extern void abort(void) __attribute__((noreturn));
#define CHECK(x) do { if(!(x)){puts("clock test failed at " #x);abort();} } while(0)
uint ticks, monotonic_seconds, monotonic_ticks;
struct spinlock tickslock;
static int clockid, invalidptr, rtcfail, copyfail;
static struct timespec result;
static struct proc proc;
struct proc *myproc(void){return &proc;}
int copyout(pde_t *pgdir,uint addr,void *src,uint len){
  CHECK(pgdir==proc.pgdir && addr==(uint)(uptr)&result && len==sizeof result);
  if(copyfail)return -1;
  result=*(struct timespec*)src;
  return 0;
}
int argint(int n,int *value){CHECK(n==0);*value=clockid;return 0;}
int argptrwrite(int n,char **p,int size){CHECK(n==1 && size==sizeof result);if(invalidptr)return -1;*p=(char*)&result;return 0;}
void acquire(struct spinlock *l){CHECK(!l->locked);l->locked=1;}
void release(struct spinlock *l){CHECK(l->locked);l->locked=0;}
int rtcgettime(struct timeval *out){if(rtcfail)return -1;*out=(struct timeval){1700000000,990000};return 0;}
int main(void)
{
  clockid=P9_CLOCK_MONOTONIC;monotonic_seconds=42949672;monotonic_ticks=95;ticks=0xffffffffU;
  CHECK(!sys_clock_gettime() && result.tv_sec==42949672 && result.tv_nsec==950000000);
  ticks=0;monotonic_ticks++;CHECK(!sys_clock_gettime() && result.tv_sec==42949672 && result.tv_nsec==960000000);
  monotonic_seconds=0x80000000U;CHECK(sys_clock_gettime()==-P9_EOVERFLOW);
  clockid=P9_CLOCK_REALTIME;CHECK(!sys_clock_gettime() && result.tv_sec==1700000000 && result.tv_nsec==990000000);
  rtcfail=1;CHECK(sys_clock_gettime()==-P9_EIO);
  clockid=-1;CHECK(sys_clock_gettime()==-P9_EINVAL);
  clockid=P9_CLOCK_MONOTONIC;invalidptr=1;CHECK(sys_clock_gettime()==-P9_EFAULT);
  invalidptr=0;monotonic_seconds=1;copyfail=1;CHECK(sys_clock_gettime()==-P9_EFAULT);
  puts("clock syscall monotonic wrap realtime error and pointer tests passed");return 0;
}
