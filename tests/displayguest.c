/* SPDX-License-Identifier: ISC */
#include <p9display.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <stdio.h>
#include <time.h>
#define CHECK(x) do{if(!(x)){puts("displayguest: FAIL " #x);return 1;}}while(0)
int shell_main(int argc,char **argv,char **envp){
    (void)argc;(void)argv;(void)envp;
    struct timespec t,u;CHECK(getpagesize()==4096 && clock_gettime(CLOCK_MONOTONIC,&t)==0 && sched_yield()==0 && clock_gettime(CLOCK_MONOTONIC,&u)==0);
    CHECK(u.tv_sec>t.tv_sec || (u.tv_sec==t.tv_sec && u.tv_nsec>=t.tv_nsec));
    struct stat st;CHECK(stat("/hello",&st)==0 && st.st_size==6);CHECK(stat("/dev/null",&st)==0 && (st.st_mode&0170000)==0020000);
    int fd=open("/hello",O_RDONLY);CHECK(fd>=0 && lseek(fd,-1,SEEK_END)==5 && lseek(fd,-2,SEEK_CUR)==3 && close(fd)==0);
    uint32_t *p=mmap(0,8192,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANON,-1,0);CHECK(p!=MAP_FAILED);
    for(unsigned i=0;i<2048;++i)CHECK(p[i]==0);
    p[0]=0x123456;pid_t child=fork();CHECK(child>=0);if(!child){p[0]=0;_exit(0);}int status;CHECK(waitpid(child,&status,0)==child && status==0 && p[0]==0x123456);
    CHECK(munmap(p,8192)==0);CHECK(munmap(p,8192)<0);
    p=mmap(0,4096,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANON,-1,0);CHECK(p!=MAP_FAILED && p[0]==0);
    struct p9_fbinfo info;CHECK(p9_fb_info(&info)==0 && info.width>=640 && info.height>=400);
    CHECK(p9_fb_span(0,p,1)<0);CHECK(p9_fb_claim()>=0);CHECK(p9_fb_claim()<0);
    for(unsigned i=0;i<1024;++i)p[i]=0xff0080;
    CHECK(p9_fb_span(0,p,1024)==1024);CHECK(p9_fb_span((uint64_t)info.width*info.height,p,1)<0);CHECK(p9_fb_span(0,(void *)4,1)<0);
    struct p9_fbrect rect={1,1,8,4,16,0,(uintptr_t)p};CHECK(p9_fb_rect(&rect)==0);rect.x=info.width;CHECK(p9_fb_rect(&rect)<0);rect.x=1;rect.pixels=4;CHECK(p9_fb_rect(&rect)<0);rect.pixels=(uintptr_t)p;rect.height=33;CHECK(p9_fb_rect(&rect)<0);rect.height=4;
    child=fork();CHECK(child>=0);if(!child){_exit(p9_fb_rect(&rect)<0 && p9_fb_span(0,p,1)<0 && p9_fb_release()<0?0:1);}CHECK(waitpid(child,&status,0)==child && status==0);
    CHECK(p9_fb_release()==0);CHECK(munmap(p,4096)==0);
    child=fork();CHECK(child>=0);if(!child){_exit(p9_fb_claim()>=0?0:1);}CHECK(waitpid(child,&status,0)==child && status==0);
    CHECK(p9_fb_claim()>=0 && p9_fb_release()==0);
    puts("displayguest: stat seek anonymous mapping fork display ownership and cleanup PASS");return 0;
}
