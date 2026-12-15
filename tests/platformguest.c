/* SPDX-License-Identifier: ISC */
#include <unistd.h>
#include <stdlib.h>
#include <stdio.h>
#include <stdint.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/select.h>
#include <poll.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <string.h>
#define CHECK(x) do {if(!(x)){puts("platformguest: failed: " #x);return 1;}}while(0)
/* force a file larger than the previous 64 KiB ELF staging limit */
static const unsigned char payload[100*1024]={[0]=0x12,[100*1024-1]=0x34};
static unsigned char payload_at(unsigned i){return ((const volatile unsigned char *)payload)[i];}
static void xmm_set(uint32_t x){__asm__ volatile("movd %0,%%xmm0"::"r"(x):"memory");}
static uint32_t xmm_get(void){uint32_t x;__asm__ volatile("movd %%xmm0,%0":"=r"(x));return x;}
int shell_main(void){
    CHECK(payload_at(0)==0x12 && payload_at(100*1024-1)==0x34);
    size_t len=2*1024*1024+4096;
    unsigned char *m=mmap(0,len,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANON,-1,0);
    if(m==MAP_FAILED){puts(errno==ENOMEM?"platformguest: mmap returned ENOMEM":"platformguest: mmap returned another error");return 1;}
    CHECK(m[0]==0 && m[len-1]==0);
    for(size_t i=0;i<len;i+=4096)m[i]=(unsigned char)(i/4096);
    CHECK(m[2*1024*1024]==0 && m[2*1024*1024-4096]==255);
    CHECK(mprotect(m+4096,4096,PROT_READ)==0 && m[4096]==1);
    CHECK(mprotect(m+4096,4096,PROT_READ|PROT_WRITE)==0);
    CHECK(munmap(m,len)==0);
    /* Full-size X11 screen and several large pixmaps in one process. */
    len=12*1024*1024;m=mmap(0,len,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANON,-1,0);
    CHECK(m!=MAP_FAILED && m[0]==0 && m[len-1]==0);
    for(size_t i=0;i<len;i+=4096)m[i]=0x5a;
    CHECK(m[len-4096]==0x5a);pid_t bigchild=fork();CHECK(bigchild>=0);
    if(!bigchild){m[0]=0x33;m[len-4096]=0x44;_exit(sched_yield()==0?0:1);}
    int bigstatus;CHECK(waitpid(bigchild,&bigstatus,0)==bigchild&&bigstatus==0&&m[0]==0x5a&&m[len-4096]==0x5a);
    char *badargv[]={"missing",0};CHECK(execve("/missing",badargv,badargv)<0&&m[0]==0x5a&&m[len-4096]==0x5a);
    CHECK(munmap(m,len)==0);
    unsigned char *big=malloc(256*1024);CHECK(big);
    big[0]=0x42;big[256*1024-1]=0x43;big=realloc(big,384*1024);CHECK(big && big[0]==0x42 && big[256*1024-1]==0x43);free(big);
    uint16_t cw;__asm__ volatile("fnstcw %0":"=m"(cw));CHECK(cw==0x037f);
    xmm_set(0x12345678);CHECK(sched_yield()==0 && xmm_get()==0x12345678);
    pid_t child=fork();CHECK(child>=0);int status;
    if(!child){if(xmm_get()!=0x12345678)_exit(1);xmm_set(0xaabbccdd);sched_yield();_exit(xmm_get()==0xaabbccdd?0:2);}
    CHECK(waitpid(child,&status,0)==child && status==0 && xmm_get()==0x12345678);
    m=mmap(0,4096,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANON,-1,0);CHECK(m!=MAP_FAILED);
    CHECK(mprotect(m,4096,PROT_READ)==0);child=fork();CHECK(child>=0);
    if(!child){*(volatile unsigned char *)m=1;_exit(2);}
    CHECK(waitpid(child,&status,0)==child && WIFSIGNALED(status) && WTERMSIG(status)==11);CHECK(munmap(m,4096)==0);
    int f[2];char ch=0;CHECK(socketpair(AF_UNIX,SOCK_STREAM,0,f)==0);
    CHECK(fcntl(f[0],F_SETFL,O_NONBLOCK)==0 && (fcntl(f[0],F_GETFL)&O_NONBLOCK));
    CHECK(read(f[0],&ch,1)==-1 && errno==EAGAIN);
    struct pollfd p={f[0],POLLIN|POLLOUT,0};CHECK(poll(&p,1,0)==1 && p.revents==POLLOUT);
    CHECK(write(f[1],"a",1)==1);fd_set r;FD_ZERO(&r);FD_SET(f[0],&r);struct timeval tv={0,0};CHECK(select(f[0]+1,&r,0,0,&tv)==1 && FD_ISSET(f[0],&r));
    CHECK(read(f[0],&ch,1)==1 && ch=='a');CHECK(close(f[1])==0);CHECK(read(f[0],&ch,1)==0);CHECK(write(f[0],"b",1)==-1 && errno==EPIPE);CHECK(close(f[0])==0);
    /* One full-capacity transfer plus a wraparound read/write. */
    static unsigned char sendbuf[8192],recvbuf[8192];for(unsigned i=0;i<sizeof(sendbuf);++i)sendbuf[i]=(unsigned char)(i*17u+3u);
    CHECK(socketpair(AF_UNIX,SOCK_STREAM,0,f)==0);
    CHECK(write(f[0],sendbuf,8192)==8192&&read(f[1],recvbuf,6144)==6144&&!memcmp(sendbuf,recvbuf,6144));
    CHECK(write(f[0],sendbuf,6144)==6144&&read(f[1],recvbuf,8192)==8192&&!memcmp(sendbuf+6144,recvbuf,2048)&&!memcmp(sendbuf,recvbuf+2048,6144));
    CHECK(close(f[0])==0&&close(f[1])==0);
    int listener=socket(AF_UNIX,SOCK_STREAM,0);CHECK(listener>=0);
    struct sockaddr_un addr={AF_UNIX,"/tmp/.X11-unix/X0"};
    CHECK(bind(listener,(struct sockaddr *)&addr,sizeof(addr))==0 && listen(listener,4)==0);
    child=fork();CHECK(child>=0);
    if(!child){close(listener);int s=socket(AF_UNIX,SOCK_STREAM,0);if(s<0 || connect(s,(struct sockaddr *)&addr,sizeof(addr))<0 || write(s,"x",1)!=1 || read(s,&ch,1)!=1 || ch!='y')_exit(3);close(s);_exit(0);}
    p=(struct pollfd){listener,POLLIN,0};CHECK(poll(&p,1,3000)==1 && (p.revents&POLLIN));
    int s=accept(listener,0,0);CHECK(s>=0 && read(s,&ch,1)==1 && ch=='x');CHECK(write(s,"y",1)==1);CHECK(waitpid(child,&status,0)==child && status==0);CHECK(close(s)==0 && close(listener)==0);
    CHECK(poll(0,0,10)==0);
    puts("platformguest: large ELF VM heap protection SSE fork local sockets poll select PASS");return 0;
}
