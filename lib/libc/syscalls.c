/* SPDX-License-Identifier: ISC */
#include "p9libc.h"
#include "syscall.h"
#include "p9display.h"
#include "sys/mman.h"
#include "time.h"
#include <stdarg.h>
int errno;
static long call(long n,long a,long b,long c) {
    __asm__ volatile("int $0x80":"+a"(n):"D"(a),"S"(b),"d"(c):"memory","cc");
    if(n<0){errno=(int)-n;return -1;}return n;
}
#define PTR(p) ((long)(uintptr_t)(p))
pid_t fork(void){return (pid_t)call(P9_SYS_FORK,0,0,0);}
int execve(const char *p,char *const a[],char *const e[]){return (int)call(P9_SYS_EXECVE,PTR(p),PTR(a),PTR(e));}
pid_t waitpid(pid_t p,int *s,int f){return (pid_t)call(P9_SYS_WAITPID,p,PTR(s),f);}
pid_t getpid(void){return (pid_t)call(P9_SYS_GETPID,0,0,0);}
pid_t getppid(void){return (pid_t)call(P9_SYS_GETPPID,0,0,0);}
_Noreturn void _exit(int s){call(P9_SYS_EXIT,s,0,0);for(;;)__asm__ volatile("ud2");}
int pipe(int f[2]){return (int)call(P9_SYS_PIPE,PTR(f),0,0);}
int kill(pid_t p,int s){return (int)call(P9_SYS_KILL,p,s,0);}
int sched_yield(void){return (int)call(P9_SYS_YIELD,0,0,0);}
ssize_t read(int fd,void *b,size_t n){if(n>1024)n=1024;return call(P9_SYS_READ,fd,PTR(b),(long)n);}
ssize_t write(int fd,const void *b,size_t n){if(n>1024)n=1024;return call(P9_SYS_WRITE,fd,PTR(b),(long)n);}
int open(const char *p,int f,...){unsigned mode=0;if(f&O_CREAT){va_list ap;va_start(ap,f);mode=va_arg(ap,unsigned);va_end(ap);}return (int)call(P9_SYS_OPEN,PTR(p),f,mode);}
int close(int fd){return (int)call(P9_SYS_CLOSE,fd,0,0);}
_Static_assert(sizeof(struct stat)==sizeof(struct p9_stat),"stat ABI");
int fstat(int fd,struct stat *s){return (int)call(P9_SYS_FSTAT,fd,PTR(s),0);}
int dup(int fd){return (int)call(P9_SYS_DUP,fd,0,0);}
int dup2(int a,int b){return (int)call(P9_SYS_DUP2,a,b,0);}
off_t lseek(int fd,off_t o,int w){return call(P9_SYS_LSEEK,fd,o,w);}
int chdir(const char *p){return (int)call(P9_SYS_CHDIR,PTR(p),0,0);}
char *getcwd(char *b,size_t n){return call(P9_SYS_GETCWD,PTR(b),(long)n,0)<0?0:b;}
int isatty(int f){long r=call(P9_SYS_ISATTY,f,0,0);if(r==0)errno=25;return r>0;}
void sync(void){(void)call(P9_SYS_SYNC,0,0,0);}
int fsync(int fd){return (int)call(P9_SYS_FSYNC,fd,0,0);}

int ftruncate(int fd,off_t n){return (int)call(P9_SYS_FTRUNCATE,fd,n,0);}
int chmod(const char *p,unsigned m){return (int)call(P9_SYS_CHMOD,PTR(p),m,0);}
int rename(const char *a,const char *b){return (int)call(P9_SYS_RENAME,PTR(a),PTR(b),0);}

int unlink(const char *p){return (int)call(P9_SYS_UNLINK,PTR(p),0,0);}
int mkdir(const char *p,unsigned m){return (int)call(P9_SYS_MKDIR,PTR(p),m,0);}
int rmdir(const char *p){return (int)call(P9_SYS_RMDIR,PTR(p),0,0);}

int stat(const char *p,struct stat *s){return (int)call(P9_SYS_STAT,PTR(p),PTR(s),0);}
int p9_fb_info(struct p9_fbinfo *p){return (int)call(P9_SYS_FB_INFO,PTR(p),0,0);}
int p9_fb_claim(void){return (int)call(P9_SYS_FB_CLAIM,1,0,0);}
int p9_fb_release(void){return (int)call(P9_SYS_FB_CLAIM,0,0,0);}
ssize_t p9_fb_span(uint64_t first,const uint32_t *p,size_t n){if(first>INT64_MAX || n>1024){errno=EINVAL;return -1;}return call(P9_SYS_FB_SPAN,(long)first,PTR(p),(long)n);}
int p9_input_poll(struct p9_input *e){return (int)call(P9_SYS_INPUT,PTR(e),0,0);}
void *mmap(void *addr,size_t n,int prot,int flags,int fd,off_t off){
    if(addr || prot!=(PROT_READ|PROT_WRITE) || flags!=(MAP_PRIVATE|MAP_ANON) || fd!=-1 || off){errno=EINVAL;return MAP_FAILED;}
    return (void *)(uintptr_t)call(P9_SYS_MAP,(long)n,0,0);
}
int munmap(void *p,size_t n){return (int)call(P9_SYS_UNMAP,PTR(p),(long)n,0);}

int clock_gettime(clockid_t id,struct timespec *ts){
    if(id!=CLOCK_MONOTONIC || !ts){errno=EINVAL;return -1;}
    long t=call(P9_SYS_UPTIME,0,0,0);if(t<0)return -1;
    ts->tv_sec=t/1000000000L;ts->tv_nsec=t%1000000000L;return 0;
}
int getpagesize(void){return 4096;}
