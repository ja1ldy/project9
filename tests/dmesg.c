/* SPDX-License-Identifier: ISC */
#include "kmsg.h"
#include "syscall.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
int shell_main(int,char **,char **);
static size_t written;
static int failed;
long p9_call(long op,long ptr,long cap,long unused){
    assert(op==P9_SYS_DMESG && cap==P9_KMSG_SIZE && !unused);
    if(failed)return -14;
    memset((void *)(uintptr_t)ptr,'x',(size_t)cap);
    return cap;
}
long p9_write(const void *p,size_t n){
    assert(n<=512 && n>0);
    if(n>127)n=127;
    for(size_t i=0;i<n;++i)assert(((const char *)p)[i]=='x');
    written+=n;return (long)n;
}
void puts9(const char *s){(void)s;}
int main(void){
    assert(shell_main(1,NULL,NULL)==0 && written==P9_KMSG_SIZE);
    failed=1;assert(shell_main(1,NULL,NULL)==1);
    assert(shell_main(2,NULL,NULL)==1);
    puts("dmesg: full snapshot, bounded writes, partial writes and error handling PASS");
    return 0;
}
