/* SPDX-License-Identifier: ISC */
#include "../user/sh.h"
int shell_main(int argc,char **argv,char **env) {
    if(argc!=2 || !equal9(argv[1],"check") || !env[0] || !equal9(env[0],"PATH=/bin:/sbin"))return 1;
    long f=p9_call(P9_SYS_OPEN,(long)(uintptr_t)"/hello",0,0);if(f<0)return 2;
    long d=p9_call(P9_SYS_DUP,f,0,0);if(d<0 || d==f)return 3;
    char c;struct p9_stat s;
    if(p9_call(P9_SYS_READ,f,(long)(uintptr_t)&c,1)!=1 || c!='h')return 4;
    if(p9_call(P9_SYS_READ,d,(long)(uintptr_t)&c,1)!=1 || c!='e')return 5;
    if(p9_call(P9_SYS_DUP2,d,10,0)!=10 || p9_call(P9_SYS_CLOSE,f,0,0) || p9_call(P9_SYS_CLOSE,d,0,0))return 6;
    if(p9_call(P9_SYS_FSTAT,10,(long)(uintptr_t)&s,0) || s.size!=6 || (s.mode&0170000)!=0100000)return 7;
    if(p9_call(P9_SYS_LSEEK,10,0,0) || p9_call(P9_SYS_READ,10,(long)(uintptr_t)&c,1)!=1 || c!='h')return 8;
    if(p9_call(P9_SYS_READ,10,0,1)!=-14 || p9_call(P9_SYS_CLOSE,10,0,0) || p9_call(P9_SYS_CLOSE,10,0,0)!=-9)return 9;
    if(p9_call(P9_SYS_FSTAT,1,(long)(uintptr_t)&s,0) || (s.mode&0170000)!=0020000)return 10;
    puts9("fdguest: argv env dup dup2 fstat seek and close PASS\n");return 0;
}
