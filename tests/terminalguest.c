/* SPDX-License-Identifier: ISC */
#include <unistd.h>
#include <termios.h>
#include <pty.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <poll.h>
#include <fcntl.h>
#include <time.h>
#include <string.h>
#include <stdio.h>
#define CHECK(x) do{if(!(x)){puts("terminalguest: failed: " #x);return 1;}}while(0)
int shell_main(void){
    unsigned char *base=sbrk(0);CHECK(base!=(void *)-1);CHECK(sbrk(8193)==base);CHECK(base[0]==0 && base[8192]==0);base[0]=0x25;base[8192]=0x42;
    pid_t child=fork();int st;CHECK(child>=0);if(!child){if(sbrk(0)!=base+8193||base[8192]!=0x42)_exit(1);base[0]=0x44;if(sbrk(-8193)!=(void *)(base+8193))_exit(2);_exit(0);}CHECK(waitpid(child,&st,0)==child && st==0 && base[0]==0x25);
    CHECK(sbrk(-8193)==base+8193 && sbrk(0)==base);CHECK(sbrk(8193)==base && base[0]==0 && base[8192]==0);CHECK(brk(base)==0);CHECK(brk(base-1)<0 && sbrk(0)==base);
    size_t n=6*1024*1024;unsigned char *p=mmap(0,n,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANON,-1,0);CHECK(p!=MAP_FAILED && p[0]==0 && p[n-1]==0);for(size_t i=0;i<n;i+=4096)p[i]=0x5a;CHECK(p[n-4096]==0x5a && munmap(p,n)==0);
    CHECK(getpgrp()>0 && getsid(0)>0);child=fork();CHECK(child>=0);if(!child){if(setsid()!=getpid()||getpgrp()!=getpid()||getsid(0)!=getpid()||setsid()!=-1)_exit(3);_exit(0);}CHECK(waitpid(child,&st,0)==child&&st==0);
    child=fork();CHECK(child>=0);if(!child){if(setpgid(0,0)||getpgrp()!=getpid()||setsid()!=-1)_exit(4);_exit(0);}CHECK(waitpid(child,&st,0)==child&&st==0);
    struct termios a;struct winsize w;CHECK(tcgetattr(0,&a)==0 && ioctl(0,TIOCGWINSZ,&w)==0 && w.ws_col>0);CHECK(tcsetattr(0,TCSANOW,&a)==0);CHECK(tcsetattr(0,TCSADRAIN,&a)==0);
    int m,s;w=(struct winsize){40,100,1000,800};CHECK(openpty(&m,&s,0,0,&w)==0 && isatty(m)&&isatty(s));w.ws_row=0;CHECK(ioctl(s,TIOCGWINSZ,&w)==0&&w.ws_row==40&&w.ws_col==100);CHECK(tcgetattr(s,&a)==0 && (a.c_lflag&ICANON));
    int available=-1;CHECK(ioctl(m,FIONREAD,&available)==0&&available==0);
    char b[32];struct pollfd f={s,POLLIN,0};CHECK(write(m,"ab",2)==2 && poll(&f,1,0)==0);CHECK(write(m,"\177c\r",3)==3 && poll(&f,1,0)==1 && (f.revents&POLLIN));CHECK(ioctl(s,FIONREAD,&available)==0&&available==3);CHECK(read(s,b,sizeof(b))==3&&!memcmp(b,"ac\n",3));CHECK(ioctl(m,FIONREAD,&available)==0&&available==8);CHECK(read(m,b,sizeof(b))==8&&!memcmp(b,"ab\b \bc\r\n",8));CHECK(ioctl(m,FIONREAD,&available)==0&&available==0);
    CHECK(write(m,"\004",1)==1 && read(s,b,sizeof(b))==0);CHECK(write(s,"ok\n",3)==3 && read(m,b,sizeof(b))==4 && !memcmp(b,"ok\r\n",4));
    cfmakeraw(&a);CHECK(write(s,"drain",5)==5);
    child=fork();CHECK(child>=0);
    if(!child){close(m);_exit(tcsetattr(s,TCSADRAIN,&a)==0?0:7);}
    struct timespec delay={0,20000000};CHECK(nanosleep(&delay,0)==0);
    CHECK(waitpid(child,&st,WNOHANG)==0);
    CHECK(read(m,b,5)==5&&!memcmp(b,"drain",5));
    CHECK(waitpid(child,&st,0)==child&&st==0);
    CHECK(tcsetattr(s,TCSADRAIN,&a)==0);
    CHECK(tcgetattr(s,&a)==0 && !(a.c_lflag&(ICANON|ECHO)));
    CHECK(write(m,"\033[D",3)==3 && read(s,b,3)==3 && !memcmp(b,"\033[D",3));
    CHECK(ioctl(m,FIONREAD,&available)==0&&available==0);
    CHECK(tcsetattr(s,TCSAFLUSH,&a)==0);CHECK(fcntl(s,F_SETFL,O_NONBLOCK)==0 && read(s,b,1)==-1 && errno==EAGAIN);CHECK(write(m,"\0\r",2)==2 && read(s,b,2)==2 && b[0]==0&&b[1]=='\r');CHECK(fcntl(s,F_SETFL,0)==0);
    child=fork();CHECK(child>=0);if(!child){close(m);if(dup2(s,0)!=0||dup2(s,1)!=1)_exit(5);close(s);if(read(0,b,1)!=1||b[0]!='x'||write(1,"y",1)!=1)_exit(6);_exit(0);}CHECK(close(s)==0 && write(m,"x",1)==1 && read(m,b,1)==1 && b[0]=='y');CHECK(waitpid(child,&st,0)==child&&st==0);CHECK(read(m,b,1)==0 && close(m)==0);
    struct timespec t={0,10000000};CHECK(nanosleep(&t,0)==0);
    puts("terminalguest: brk large VM sessions process groups termios PTY ioctl poll and fork PASS");return 0;
}
