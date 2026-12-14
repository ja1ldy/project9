/* SPDX-License-Identifier: ISC */
#include "../user/sh.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static char output[4096];static size_t used;
static const char *input;
long p9_write(const void *p,size_t n) {assert(n<sizeof(output)-used);memcpy(output+used,p,n);used+=n;output[used]=0;return (long)n;}
long p9_read(void *p,size_t n) {assert(n==1);if(!*input) return 0;*(char *)p=*input++;return 1;}
void puts9(const char *s) {p9_write(s,strlen9(s));}
void number9(uint64_t n) {char b[32];snprintf(b,sizeof(b),"%llu",(unsigned long long)n);puts9(b);}
long p9_call(long n,long a,long b,long c) {
    (void)b;(void)c;
    switch(n) {
    case P9_SYS_ISATTY:return a<=2?1:-9;
    case P9_SYS_READ:
        if(a==3) {static int done;if(done++) return 0;memcpy((void *)(uintptr_t)b,"hello file\n",11);return 11;}
        return a?-9:-14;
    case P9_SYS_MEMINFO:if(!a)return -14;*(struct p9_meminfo *)(uintptr_t)a=(struct p9_meminfo){8192,4096};return 0;
    case P9_SYS_GETPID:return 2;
    case P9_SYS_UPTIME:return 2000000000;
    case P9_SYS_BOOTMODE:return 1;
    case P9_SYS_OPEN:return !strcmp((const char *)(uintptr_t)a,"/hello")?3:-2;
    case P9_SYS_CLOSE:return 0;

    default:assert(0 && "unexpected call");return -1;
    }
}
int main(void) {
    char s[]=" \talpha beta  gamma ";char *v[3];
    assert(split9(s,v,3)==3 && equal9(v[0],"alpha") && equal9(v[2],"gamma"));
    char too[]="a b";assert(split9(too,v,1)==-1);
    char empty[]=" \t";assert(split9(empty,v,3)==0);
    input="help\nuname -m\necho hello world\necho xy\bZ\nfree\nuptime\npid\nbootmode\ncat /hello\nls /absent\nbad\necho aborted\003exit\n";
    assert(shell_main()==0);
    assert(strncmp(output,"\n\nProject9/amd64 0.7 bootstrap shell\nType 'help' for commands.\n# ",strlen("\n\nProject9/amd64 0.7 bootstrap shell\nType 'help' for commands.\n# "))==0);
    assert(strstr(output,"\n# help") && !strstr(output,"p9> "));
    assert(strstr(output,"help uname echo uptime free pid bootmode ls cat exit\n"));
    assert(strstr(output,"\namd64\n") && strstr(output,"\nhello world\n") && strstr(output,"\nxZ\n"));
    assert(strstr(output,"4 KiB available / 8 KiB managed\n") && strstr(output,"2 seconds\n"));
    assert(strstr(output,"\n2\n") && strstr(output,"\nsingle-user\n") && strstr(output,"unknown command\n") && strstr(output,"^C\n"));
    assert(!strstr(output,"\naborted\n"));assert(strstr(output,"hello file\n") && strstr(output,"cannot open\n"));
    char longline[160];memset(longline,'a',150);memcpy(longline+150,"\nexit\n",7);
    input=longline;used=0;output[0]=0;assert(shell_main()==0 && strstr(output,"line too long\n"));
    input="\004";used=0;output[0]=0;assert(shell_main()==0);
    puts("shell: tokenization, builtins, editing, cancellation, overflow and EOF PASS (mock syscall backend)");
}
