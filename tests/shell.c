/* SPDX-License-Identifier: ISC */
#include "../user/sh.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int shell_main(void);
static char output[4096];static size_t used;static const char *input;
static unsigned commands,changed;
long p9_write(const void *p,size_t n) {assert(n<sizeof(output)-used);memcpy(output+used,p,n);used+=n;output[used]=0;return (long)n;}
long p9_read(void *p,size_t n) {assert(n==1);if(!*input)return 0;*(char *)p=*input++;return 1;}
void puts9(const char *s) {p9_write(s,strlen9(s));}
void number9(uint64_t n) {char b[32];snprintf(b,sizeof(b),"%llu",(unsigned long long)n);puts9(b);}
long p9_call(long n,long a,long b,long c) {
    if(n==P9_SYS_CHDIR) {assert(!strcmp((const char *)(uintptr_t)a,"/etc"));++changed;return 0;}
    if(n==P9_SYS_ALLOC_ENABLED)return 0;
    assert(n==P9_SYS_RUN);++commands;char **v=(char **)(uintptr_t)b,**e=(char **)(uintptr_t)c;
    assert(!strcmp(e[0],"PATH=/bin:/sbin") && !strcmp(e[1],"HOME=/root") && !e[3]);
    const char *path=(const char *)(uintptr_t)a;
    if(!strcmp(path,"/bin/echo")) {assert(v[1] && !strcmp(v[1],"xZ") && !v[2]);return 0;}
    if(!strcmp(path,"/bin/pwd")) {assert(!v[1]);return 0;}
    assert(!strcmp(path,"/bin/missing") || !strcmp(path,"/sbin/missing"));return -2;
}
int main(void) {
    char s[]=" \talpha beta  gamma ";char *v[3];assert(split9(s,v,3)==3 && equal9(v[0],"alpha") && equal9(v[2],"gamma"));
    char too[]="a b";assert(split9(too,v,1)==-1);char empty[]=" \t";assert(split9(empty,v,3)==0);
    input="echo Z\033[Dx\ncd /etc\npwd\nmissing\necho aborted\003\004";
    assert(shell_main()==0 && commands==4 && changed==1);assert(strstr(output,"missing: cannot execute\n") && strstr(output,"^C\n"));
    char longline[160];memset(longline,'a',150);memcpy(longline+150,"\n\004",3);input=longline;used=0;output[0]=0;assert(shell_main()==0 && strstr(output,"line too long\n"));
    input="echo x > /hello\necho x |\n\004";used=0;output[0]=0;
    assert(shell_main()==0 && strstr(output,"regular file truncation not supported") && strstr(output,"syntax error"));
    puts("shell: external dispatch, argv/env, cd, editing, cancellation, overflow and EOF PASS (mock syscall backend)");
}
