/* SPDX-License-Identifier: ISC */
#include "p9libc.h"
#include "../user/sh.h"
static volatile unsigned private_word=42;
int shell_main(void) {
    int f[2],st;char b[700];pid_t parent=getpid();
    if(parent<=1 || getppid()<=0 || pipe(f))return 1;
    pid_t p=fork();if(p<0)return 2;
    if(!p){
        if(getppid()!=parent || getpid()==parent || close(f[0]))_exit(3);
        private_word=99;for(unsigned i=0;i<sizeof(b);++i)b[i]=(char)(i%93+33);
        size_t n=0;while(n<sizeof(b)){ssize_t k=write(f[1],b+n,sizeof(b)-n);if(k<=0)_exit(4);n+=(size_t)k;}
        close(f[1]);_exit(7);
    }
    if(close(f[1]))return 5;
    size_t n=0;while(n<sizeof(b)){ssize_t k=read(f[0],b+n,sizeof(b)-n);if(k<=0)return 6;n+=(size_t)k;}
    for(unsigned i=0;i<sizeof(b);++i)if(b[i]!=(char)(i%93+33))return 7;
    if(read(f[0],b,1)!=0 || close(f[0]) || waitpid(p,&st,0)!=p || !WIFEXITED(st) || WEXITSTATUS(st)!=7 || private_word!=42)return 8;
    if(waitpid(p,&st,0)!=-1 || errno!=ECHILD)return 9;
    p=fork();if(p<0)return 10;
    if(!p){char *av[]={"true",0},*ev[]={0};if(execve("/missing",av,ev)!=-1 || errno!=ENOEXEC)_exit(11);execve("/bin/true",av,ev);_exit(12);}
    if(waitpid(p,&st,0)!=p || st)return 13;
    p=fork();if(p<0)return 14;
    if(!p)for(;;)++private_word;
    /* child cannot yield voluntarily, so this requires timer preemption */
    if(sched_yield() || kill(p,SIGTERM) || waitpid(p,&st,0)!=p || !WIFSIGNALED(st) || WTERMSIG(st)!=SIGTERM)return 15;
    int z=open("/dev/zero",O_RDONLY);struct stat statbuf;if(z<0 || fstat(z,&statbuf) || (statbuf.st_mode&0170000)!=0020000 || read(z,b,32)!=32)return 16;
    for(unsigned i=0;i<32;++i)if(b[i])return 17;
    if(write(z,b,1)!=-1 || errno!=EBADF || close(z))return 18;
    int d=open("/dev/null",O_RDWR);if(d<0 || write(d,b,32)!=32 || read(d,b,1)!=0 || close(d))return 19;
    int t=open("/dev/tty",O_RDWR);if(t<0 || !isatty(t) || close(t))return 20;
    puts9("procguest: fork exec wait pipe isolation preemption signal and devfs PASS\n");return 0;
}
