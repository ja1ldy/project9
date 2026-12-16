/* SPDX-License-Identifier: ISC */
#include "p9libc.h"
#include "syscall.h"
#include "p9display.h"
#include "sys/mman.h"
#include "time.h"
#include <stdarg.h>
#include "sys/socket.h"
#include "poll.h"
#include "sys/select.h"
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
ssize_t read(int fd,void *b,size_t n){if(n>65536)n=65536;return call(P9_SYS_READ,fd,PTR(b),(long)n);}
ssize_t write(int fd,const void *b,size_t n){if(n>65536)n=65536;return call(P9_SYS_WRITE,fd,PTR(b),(long)n);}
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
int symlink(const char *target,const char *path){return (int)call(P9_SYS_SYMLINK,PTR(target),PTR(path),0);}
int p9_mount(const char *dev,const char *dir,int rw){return (int)call(P9_SYS_MOUNT,PTR(dev),PTR(dir),rw);}
int p9_umount(const char *dir){return (int)call(P9_SYS_UMOUNT,PTR(dir),0,0);}
int fsync(int fd){return (int)call(P9_SYS_FSYNC,fd,0,0);}

int ftruncate(int fd,off_t n){return (int)call(P9_SYS_FTRUNCATE,fd,n,0);}
int fchmod(int fd,mode_t mode){return (int)call(P9_SYS_FCHMOD,fd,mode,0);}
int chmod(const char *p,unsigned m){return (int)call(P9_SYS_CHMOD,PTR(p),m,0);}
int rename(const char *a,const char *b){return (int)call(P9_SYS_RENAME,PTR(a),PTR(b),0);}

int unlink(const char *p){return (int)call(P9_SYS_UNLINK,PTR(p),0,0);}
int mkdir(const char *p,unsigned m){return (int)call(P9_SYS_MKDIR,PTR(p),m,0);}
int rmdir(const char *p){return (int)call(P9_SYS_RMDIR,PTR(p),0,0);}

int lstat(const char *p,struct stat *s){return (int)call(P9_SYS_STAT,PTR(p),PTR(s),1);}
ssize_t readlink(const char *p,char *s,size_t n){return call(P9_SYS_READLINK,PTR(p),PTR(s),n);}
mode_t umask(mode_t m){return (mode_t)call(P9_SYS_UMASK,m,0,0);}
char *ttyname(int fd){static char name[16];return call(P9_SYS_TTYNAME,fd,PTR(name),sizeof(name))<0?0:name;}
int flock(int fd,int op){return (int)call(P9_SYS_FLOCK,fd,op,0);}
int getentropy(void *p,size_t n){if(n>256){errno=EIO;return -1;}return (int)call(P9_SYS_ENTROPY,n,PTR(p),0);}
long p9_usage_ns(int children){return call(P9_SYS_RUSAGE,children,0,0);}
int stat(const char *p,struct stat *s){return (int)call(P9_SYS_STAT,PTR(p),PTR(s),0);}
int p9_fb_info(struct p9_fbinfo *p){return (int)call(P9_SYS_FB_INFO,PTR(p),0,0);}
int p9_fb_claim(void){return (int)call(P9_SYS_FB_CLAIM,1,0,0);}
int p9_fb_release(void){return (int)call(P9_SYS_FB_CLAIM,0,0,0);}
int p9_fb_rect(const struct p9_fbrect *r){return call(P9_SYS_FB_RECT,PTR(r),0,0);}
ssize_t p9_fb_span(uint64_t first,const uint32_t *p,size_t n){if(first>INT64_MAX || n>1024){errno=EINVAL;return -1;}return call(P9_SYS_FB_SPAN,(long)first,PTR(p),(long)n);}
int p9_input_poll(struct p9_input *e){return (int)call(P9_SYS_INPUT,PTR(e),0,0);}
void *mmap(void *addr,size_t n,int prot,int flags,int fd,off_t off){
    if(addr || prot!=(PROT_READ|PROT_WRITE) || flags!=(MAP_PRIVATE|MAP_ANON) || fd!=-1 || off){errno=EINVAL;return MAP_FAILED;}
    return (void *)(uintptr_t)call(P9_SYS_MAP,(long)n,0,0);
}
int munmap(void *p,size_t n){return (int)call(P9_SYS_UNMAP,PTR(p),(long)n,0);}

int clock_gettime(clockid_t id,struct timespec *ts){
    if((id!=CLOCK_MONOTONIC && id!=CLOCK_REALTIME) || !ts){errno=EINVAL;return -1;}
    if(id==CLOCK_REALTIME){long t=call(P9_SYS_REALTIME,0,0,0);if(t<0)return -1;ts->tv_sec=t;ts->tv_nsec=0;return 0;}
    long t=call(P9_SYS_UPTIME,0,0,0);if(t<0)return -1;
    ts->tv_sec=t/1000000000L;ts->tv_nsec=t%1000000000L;return 0;
}
int getpagesize(void){return 4096;}

int mprotect(void *p,size_t n,int prot){return (int)call(P9_SYS_MPROTECT,PTR(p),(long)n,prot);}
int socket(int d,int t,int p){return (int)call(P9_SYS_SOCKET,d,t,p);}
int socketpair(int d,int t,int p,int f[2]){if(d!=AF_UNIX || t!=SOCK_STREAM || p){errno=EINVAL;return -1;}return (int)call(P9_SYS_SOCKETPAIR,PTR(f),0,0);}
int bind(int fd,const struct sockaddr *a,socklen_t n){return (int)call(P9_SYS_BIND,fd,PTR(a),n);}
int connect(int fd,const struct sockaddr *a,socklen_t n){return (int)call(P9_SYS_CONNECT,fd,PTR(a),n);}
int listen(int fd,int n){return (int)call(P9_SYS_LISTEN,fd,n,0);}
int accept(int fd,struct sockaddr *a,socklen_t *n){
    if(a && !n){errno=EINVAL;return -1;}int r=(int)call(P9_SYS_ACCEPT,fd,0,0);if(r>=0 && n)*n=0;return r;
}
int fcntl(int fd,int cmd,...){int arg=0;if(cmd==F_SETFL||cmd==F_SETFD||cmd==F_DUPFD||cmd==F_DUPFD_CLOEXEC){va_list ap;va_start(ap,cmd);arg=va_arg(ap,int);va_end(ap);}return (int)call(P9_SYS_FCNTL,fd,cmd,arg);}
_Static_assert(sizeof(struct pollfd)==sizeof(struct p9_pollfd),"poll ABI");
int poll(struct pollfd *p,nfds_t n,int t){return (int)call(P9_SYS_POLL,PTR(p),(long)n,t);}
int select(int n,fd_set *r,fd_set *w,fd_set *e,struct timeval *t){
    if(n<0 || n>FD_SETSIZE || (t && (t->tv_sec<0 || t->tv_sec>2147482 || t->tv_usec<0 || t->tv_usec>=1000000))){errno=EINVAL;return -1;}
    struct pollfd f[FD_SETSIZE];unsigned nr=0;for(int i=0;i<n;++i){short events=(r && FD_ISSET(i,r)?POLLIN:0)|(w && FD_ISSET(i,w)?POLLOUT:0);if(events || (e && FD_ISSET(i,e)))f[nr++]=(struct pollfd){i,events,0};}
    int ms=t?(int)(t->tv_sec*1000+(t->tv_usec+999)/1000):-1;
    if(poll(f,nr,ms)<0)return -1;
    for(unsigned i=0;i<nr;++i)if(f[i].revents&POLLNVAL){errno=EBADF;return -1;}
    unsigned rb=0,wb=0;int count=0;for(unsigned i=0;i<nr;++i){unsigned bit=1u<<f[i].fd;
        if((f[i].events&POLLIN) && (f[i].revents&(POLLIN|POLLHUP|POLLERR))){rb|=bit;++count;}
        if((f[i].events&POLLOUT) && (f[i].revents&(POLLOUT|POLLERR))){wb|=bit;++count;}}
    if(r)r->bits=rb;
    if(w)w->bits=wb;
    if(e)e->bits=0;
    return count;
}

int brk(void *p){if(!p){errno=EINVAL;return -1;}return call(P9_SYS_BRK,PTR(p),0,0)<0?-1:0;}
void *sbrk(intptr_t delta){long cur=call(P9_SYS_BRK,0,0,0);if(cur<0)return (void *)-1;
    if((delta>0 && (uintptr_t)delta>INTPTR_MAX-(uintptr_t)cur) || (delta<0 && (uintptr_t)cur<(uintptr_t)0-(uintptr_t)delta)){errno=ENOMEM;return (void *)-1;}
    if(delta && brk((void *)((uintptr_t)cur+(uintptr_t)delta))<0)return (void *)-1;
    return (void *)(uintptr_t)cur;}

#include "termios.h"
#include "pty.h"
#include "sys/ioctl.h"
int tcgetattr(int fd,struct termios *a){return (int)call(P9_SYS_TTYCTL,fd,P9_TTY_GET,PTR(a));}
int tcsetattr(int fd,int how,const struct termios *a){
    unsigned op;
    switch(how){case TCSANOW:op=P9_TTY_SET;break;case TCSADRAIN:op=P9_TTY_SETDRAIN;break;
    case TCSAFLUSH:op=P9_TTY_SETFLUSH;break;default:errno=EINVAL;return -1;}
    return (int)call(P9_SYS_TTYCTL,fd,op,PTR(a));
}
int tcflush(int fd,int how){if(how!=TCIFLUSH){errno=EINVAL;return -1;}return (int)call(P9_SYS_TTYCTL,fd,P9_TTY_FLUSHIN,0);}
void cfmakeraw(struct termios *a){a->c_iflag=a->c_oflag=a->c_lflag=0;a->c_cflag=CREAD|CS8;a->c_cc[VMIN]=1;a->c_cc[VTIME]=0;}
speed_t cfgetispeed(const struct termios *a){return a->c_ispeed;}
speed_t cfgetospeed(const struct termios *a){return a->c_ospeed;}
int cfsetispeed(struct termios *a,speed_t s){a->c_ispeed=s;return 0;}
int cfsetospeed(struct termios *a,speed_t s){a->c_ospeed=s;return 0;}
int ioctl(int fd,unsigned long op,...){if(op==P9_DIOCGINFO){va_list ap;va_start(ap,op);struct p9_disk_geometry *p=va_arg(ap,struct p9_disk_geometry *);va_end(ap);return (int)call(P9_SYS_DISKINFO,fd,PTR(p),0);}if(op==FIONREAD){va_list ap;va_start(ap,op);int *p=va_arg(ap,int *);va_end(ap);return (int)call(P9_SYS_FIONREAD,fd,PTR(p),0);}if(op==TIOCSCTTY)return (int)call(P9_SYS_TTYCTL,fd,P9_TTY_CTTY,0);if(op!=TIOCGWINSZ && op!=TIOCSWINSZ){errno=25;return -1;}
    va_list ap;va_start(ap,op);struct winsize *p=va_arg(ap,struct winsize *);va_end(ap);return (int)call(P9_SYS_TTYCTL,fd,op==TIOCGWINSZ?P9_TTY_GETWIN:P9_TTY_SETWIN,PTR(p));}
int openpty(int *master,int *slave,char *name,const struct termios *a,const struct winsize *w){
    if(!master||!slave||name){errno=EINVAL;return -1;}int f[2];if(call(P9_SYS_OPENPTY,PTR(f),0,0)<0)return -1;
    if((a && tcsetattr(f[1],TCSANOW,a)<0)||(w && ioctl(f[1],TIOCSWINSZ,(struct winsize *)w)<0)){int e=errno;close(f[0]);close(f[1]);errno=e;return -1;}
    *master=f[0];*slave=f[1];return 0;
}

pid_t getpgid(pid_t p){return (pid_t)call(P9_SYS_GETPGID,p,0,0);}
pid_t getpgrp(void){return getpgid(0);}
int setpgid(pid_t p,pid_t g){return (int)call(P9_SYS_SETPGID,p,g,0);}
pid_t getsid(pid_t p){return (pid_t)call(P9_SYS_GETSID,p,0,0);}
pid_t setsid(void){return (pid_t)call(P9_SYS_SETSID,0,0,0);}
int nanosleep(const struct timespec *t,struct timespec *rem){
    if(!t||t->tv_sec<0||t->tv_sec>2147482||t->tv_nsec<0||t->tv_nsec>=1000000000L){errno=EINVAL;return -1;}
    struct timespec before={0,0},after={0,0};if(clock_gettime(CLOCK_MONOTONIC,&before)<0)return -1;
    long ns=t->tv_sec*1000000000L+t->tv_nsec;
    if(poll(0,0,(int)(t->tv_sec*1000+(t->tv_nsec+999999)/1000000))<0){int e=errno;if(rem&&e==EINTR&&clock_gettime(CLOCK_MONOTONIC,&after)==0){long elapsed=(after.tv_sec-before.tv_sec)*1000000000L+after.tv_nsec-before.tv_nsec;long left=elapsed>=ns?0:ns-elapsed;*rem=(struct timespec){left/1000000000L,left%1000000000L};}errno=e;return -1;}
    if(rem)*rem=(struct timespec){0,0};
    return 0;
}

#include "signal.h"
/* handler return uses an executable libc trampoline, not an executable stack */
__attribute__((naked,noreturn)) static void signal_return(void){__asm__ volatile("mov $62,%eax; int $0x80; ud2");}
int sigaction(int sig,const struct sigaction *a,struct sigaction *old){
    struct p9_sigaction in,out;if(a)in=(struct p9_sigaction){(uintptr_t)a->sa_handler,(uintptr_t)signal_return,a->sa_mask,(unsigned)a->sa_flags};
    int r=(int)call(P9_SYS_SIGACTION,sig,a?PTR(&in):0,old?PTR(&out):0);
    if(!r&&old)*old=(struct sigaction){(sighandler_t)(uintptr_t)out.handler,out.mask,(int)out.flags};
    return r;
}
int sigprocmask(int how,const sigset_t *s,sigset_t *old){return (int)call(P9_SYS_SIGMASK,how,PTR(s),PTR(old));}
int sigpending(sigset_t *s){return (int)call(P9_SYS_SIGPENDING,PTR(s),0,0);}
int sigemptyset(sigset_t *s){*s=0;return 0;}
int sigfillset(sigset_t *s){*s=UINT32_C(0x7fffffff);return 0;}
int sigaddset(sigset_t *s,int n){if(n<=0||n>=NSIG){errno=EINVAL;return -1;}*s|=P9_SIGBIT(n);return 0;}
int sigdelset(sigset_t *s,int n){if(n<=0||n>=NSIG){errno=EINVAL;return -1;}*s&=~P9_SIGBIT(n);return 0;}
int sigismember(const sigset_t *s,int n){if(n<=0||n>=NSIG){errno=EINVAL;return -1;}return !!(*s&P9_SIGBIT(n));}
sighandler_t signal(int n,sighandler_t f){struct sigaction a={f,0,SA_RESTART},old={0};return sigaction(n,&a,&old)<0?SIG_ERR:old.sa_handler;}
int raise(int n){return kill(getpid(),n);}
pid_t tcgetpgrp(int fd){return (pid_t)call(P9_SYS_TTYCTL,fd,P9_TTY_GETPGRP,0);}
int tcsetpgrp(int fd,pid_t g){return (int)call(P9_SYS_TTYCTL,fd,P9_TTY_SETPGRP,g);}

int sigsuspend(const sigset_t *s){return (int)call(P9_SYS_SIGSUSPEND,PTR(s),0,0);}
/* internal helpers for sigsetjmp/siglongjmp */
void p9_sigjmp_save(uint64_t *b,int save){b[8]=0;b[9]=0;if(save){sigset_t mask;if(!sigprocmask(SIG_SETMASK,0,&mask)){b[8]=1;b[9]=mask;}}}
void p9_sigjmp_restore(const uint64_t *b){(void)call(P9_SYS_SIGJUMP,(long)b[6],(long)b[8],(long)b[9]);}
char *strsignal(int s){switch(s){case SIGHUP:return "hangup";case SIGINT:return "interrupt";case SIGQUIT:return "quit";case SIGILL:return "illegal instruction";case SIGABRT:return "abort";case SIGFPE:return "floating point exception";case SIGKILL:return "killed";case SIGSEGV:return "segmentation fault";case SIGPIPE:return "broken pipe";case SIGTERM:return "terminated";case SIGUSR1:return "user signal 1";case SIGUSR2:return "user signal 2";case SIGCHLD:return "child status changed";case SIGCONT:return "continued";case SIGSTOP:case SIGTSTP:return "stopped";case SIGTTIN:return "background terminal read";case SIGTTOU:return "background terminal write";case SIGWINCH:return "window size changed";case SIGALRM:return "alarm";default:return "unknown signal";}}

int killpg(pid_t p,int sig){if(p<0||p==1){errno=EINVAL;return -1;}return kill(-p,sig);}
unsigned alarm(unsigned n){long r=call(P9_SYS_ALARM,n,0,0);return r<0?0:(unsigned)r;}
int access(const char *s,int mode){return (int)call(P9_SYS_ACCESS,PTR(s),mode,0);}
