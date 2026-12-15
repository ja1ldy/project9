/* SPDX-License-Identifier: ISC */
#include "../../../user/sh.h"
#include "kmsg.h"
int shell_main(int argc,char **argv,char **envp) {
    static char log[P9_KMSG_SIZE];
    (void)argv;(void)envp;
    if(argc!=1){puts9("usage: dmesg\n");return 1;}
    long n=p9_call(P9_SYS_DMESG,(long)(uintptr_t)log,sizeof(log),0);
    if(n<0 || (size_t)n>sizeof(log)){puts9("dmesg: cannot read kernel messages\n");return 1;}
    for(long i=0;i<n;){
        size_t count=(size_t)(n-i);if(count>512)count=512;
        long w=p9_write(log+i,count);if(w<=0 || (size_t)w>count)return 1;i+=w;
    }
    return 0;
}
