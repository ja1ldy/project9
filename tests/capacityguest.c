/* SPDX-License-Identifier: ISC */
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <pty.h>
#include <sys/wait.h>
#include <sys/socket.h>
#include <sys/resource.h>
#include <signal.h>
#define N 24
#define CHECK(x) do {if(!(x)){puts("capacityguest: failed: " #x);goto fail;}}while(0)
int shell_main(void){
    pid_t pids[N]={0};int gate[2]={-1,-1},ready[2]={-1,-1};
    struct rlimit lim;CHECK(sysconf(_SC_CHILD_MAX)>=63&&getrlimit(RLIMIT_NPROC,&lim)==0&&lim.rlim_cur==64);
    CHECK(pipe(gate)==0);CHECK(pipe(ready)==0);
    for(int i=0;i<N;i++){
        /* Keep each child alive and holding its own PTY pair. */
        pid_t pid=fork();CHECK(pid>=0);
        if(!pid){int m,s;char c;close(gate[1]);close(ready[0]);if(openpty(&m,&s,0,0,0)<0)_exit(2);if(write(ready[1],"r",1)!=1)_exit(4);close(ready[1]);if(read(gate[0],&c,1)!=1)_exit(3);close(m);close(s);_exit(0);}
        pids[i]=pid;
    }
    close(gate[0]);gate[0]=-1;close(ready[1]);ready[1]=-1;
    for(int i=0;i<N;i++){char c;CHECK(read(ready[0],&c,1)==1&&c=='r');}
    close(ready[0]);ready[0]=-1;
    /* Child exit status validates every PTY allocation. */
    for(int i=0;i<N;i++)CHECK(write(gate[1],"x",1)==1);
    close(gate[1]);gate[1]=-1;
    for(int i=0;i<N;i++){int status;CHECK(waitpid(pids[i],&status,0)==pids[i]&&status==0);pids[i]=0;}
    puts("capacityguest: 24 processes and PTYs PASS");return 0;
fail:
    if(gate[0]>=0)close(gate[0]);
    if(gate[1]>=0)close(gate[1]);
    if(ready[0]>=0)close(ready[0]);
    if(ready[1]>=0)close(ready[1]);
    for(int i=0;i<N;i++)if(pids[i]>0){kill(pids[i],SIGKILL);waitpid(pids[i],0,0);}
    return 1;
}
