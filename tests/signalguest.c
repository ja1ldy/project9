/* SPDX-License-Identifier: ISC */
#include <signal.h>
#include <unistd.h>
#include <sys/wait.h>
#include <termios.h>
#include <sys/ioctl.h>
#include <pty.h>
#include <stdio.h>
#include <time.h>
#include <setjmp.h>
#define CHECK(x) do{if(!(x)){puts("signalguest: failed: " #x);return 1;}}while(0)
static volatile sig_atomic_t seen,child_seen,win;
static void handler(int sig){seen=sig;}
static void child_handler(int sig){child_seen=sig;}
static void win_handler(int sig){win=sig;}
static sigjmp_buf jumpbuf;
static void jump_handler(int sig){siglongjmp(jumpbuf,sig);}
int shell_main(void){
    struct sigaction a={handler,0,0},old;sigset_t mask,pending;
    CHECK(sigaction(SIGUSR1,&a,&old)==0 && old.sa_handler==SIG_DFL);
    CHECK(sigemptyset(&mask)==0 && sigaddset(&mask,SIGUSR1)==0 && sigprocmask(SIG_BLOCK,&mask,0)==0);
    CHECK(raise(SIGUSR1)==0 && seen==0 && sigpending(&pending)==0 && sigismember(&pending,SIGUSR1)==1);
    CHECK(sigprocmask(SIG_UNBLOCK,&mask,0)==0 && seen==SIGUSR1);
    CHECK(signal(SIGUSR1,SIG_IGN)==handler && raise(SIGUSR1)==0);
    CHECK(sigaction(SIGKILL,&a,0)<0);
    CHECK(signal(SIGUSR2,jump_handler)!=SIG_ERR);int jump=sigsetjmp(jumpbuf,1);if(!jump){raise(SIGUSR2);return 1;}CHECK(jump==SIGUSR2);
    CHECK(signal(SIGUSR1,handler)!=SIG_ERR);seen=0;CHECK(raise(SIGUSR1)==0&&seen==SIGUSR1);
    CHECK(sigprocmask(SIG_BLOCK,&mask,0)==0);seen=0;CHECK(raise(SIGUSR1)==0&&seen==0);
    sigset_t empty;sigemptyset(&empty);CHECK(sigsuspend(&empty)==-1&&errno==EINTR&&seen==SIGUSR1);
    CHECK(sigprocmask(SIG_SETMASK,0,&pending)==0&&sigismember(&pending,SIGUSR1)==1);CHECK(sigprocmask(SIG_SETMASK,&empty,0)==0);
    seen=0;CHECK(signal(SIGALRM,handler)!=SIG_ERR && alarm(1)==0);CHECK(sigsuspend(&empty)==-1&&errno==EINTR&&seen==SIGALRM);CHECK(alarm(0)==0);
    int st;pid_t p=fork();CHECK(p>=0);if(!p){for(;;)sched_yield();}
    CHECK(kill(p,SIGSTOP)==0 && waitpid(p,&st,WUNTRACED)==p && WIFSTOPPED(st) && WSTOPSIG(st)==SIGSTOP);
    CHECK(kill(p,SIGCONT)==0 && waitpid(p,&st,WCONTINUED)==p && WIFCONTINUED(st));
    CHECK(kill(p,SIGTERM)==0 && waitpid(p,&st,0)==p && WIFSIGNALED(st) && WTERMSIG(st)==SIGTERM);
    a.sa_handler=child_handler;a.sa_flags=SA_RESTART;CHECK(sigaction(SIGCHLD,&a,0)==0);
    p=fork();CHECK(p>=0);if(!p)_exit(23);CHECK(waitpid(p,&st,0)==p && WEXITSTATUS(st)==23);CHECK(sched_yield()==0 && child_seen==SIGCHLD);
    /* child creates a session and acquires its PTY, then receives window and tty signals */
    int m,s,ready[2];CHECK(openpty(&m,&s,0,0,0)==0 && pipe(ready)==0);
    p=fork();CHECK(p>=0);if(!p){close(m);close(ready[0]);if(setsid()!=getpid()||ioctl(s,TIOCSCTTY,0)<0||tcgetpgrp(s)!=getpid()||tcsetpgrp(s,getpid())<0)_exit(3);
        int ctty=open("/dev/tty",O_RDWR);if(ctty<0||tcgetpgrp(ctty)!=getpid()||close(ctty)<0)_exit(8);
        struct termios t;if(tcgetattr(s,&t)<0)_exit(4);if(!(t.c_lflag&ISIG)||t.c_cc[VINTR]!=3||t.c_cc[VSUSP]!=26)_exit(5);
        if(signal(SIGWINCH,win_handler)==SIG_ERR||signal(SIGINT,handler)==SIG_ERR)_exit(6);
        seen=0;if(write(ready[1],"r",1)!=1)_exit(7);
        while(win!=SIGWINCH||seen!=SIGINT)sched_yield();
        _exit(0);}
    close(s);close(ready[1]);char b;CHECK(read(ready[0],&b,1)==1&&b=='r');close(ready[0]);struct winsize w={30,90,0,0};CHECK(ioctl(m,TIOCSWINSZ,&w)==0&&write(m,"\003",1)==1);
    CHECK(waitpid(p,&st,0)==p && st==0 && close(m)==0);
    CHECK(openpty(&m,&s,0,0,0)==0 && pipe(ready)==0);
    p=fork();CHECK(p>=0);if(!p){close(m);close(ready[0]);if(setsid()!=getpid()||ioctl(s,TIOCSCTTY,0)<0)_exit(9);
        if(write(ready[1],"r",1)!=1)_exit(10);
        for(;;)sched_yield();}
    close(s);close(ready[1]);CHECK(read(ready[0],&b,1)==1);close(ready[0]);
    CHECK(write(m,"\032",1)==1 && waitpid(p,&st,WUNTRACED)==p && WIFSTOPPED(st) && WSTOPSIG(st)==SIGTSTP);
    CHECK(kill(p,SIGCONT)==0 && waitpid(p,&st,WCONTINUED)==p && WIFCONTINUED(st));
    CHECK(write(m,"\003",1)==1 && waitpid(p,&st,0)==p && WIFSIGNALED(st) && WTERMSIG(st)==SIGINT);close(m);
    p=fork();CHECK(p>=0);if(!p){int f[2];if(pipe(f)<0||close(f[0])<0)_exit(11);signal(SIGPIPE,SIG_DFL);write(f[1],"x",1);_exit(12);}
    CHECK(waitpid(p,&st,0)==p && WIFSIGNALED(st) && WTERMSIG(st)==SIGPIPE);
    puts("signalguest: handlers masks child events stop continue PTY foreground and signals PASS");return 0;
}
