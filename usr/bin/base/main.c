/* SPDX-License-Identifier: ISC */
#include "../../../user/sh.h"
static long open9(const char *path) {return p9_call(P9_SYS_OPEN,(long)(uintptr_t)path,0,0);}
static int filecmd(const char *path,int list) {
    long fd=open9(path);if(fd<0) {puts9("cannot open ");puts9(path);puts9("\n");return 1;}
    long r;struct p9_stat st;
    if(p9_call(P9_SYS_FSTAT,fd,(long)(uintptr_t)&st,0)<0) r=-1;
    else if(list && (st.mode&0170000)!=0040000) {puts9(path);puts9("\n");r=0;}
    else if(list) {struct p9_dirent d;while((r=p9_call(P9_SYS_READDIR,fd,(long)(uintptr_t)&d,0))>0) {if(list==1 && d.name[0]=='.') continue;puts9(d.name);puts9("\n");}}
    else {char b[512];while((r=p9_call(P9_SYS_READ,fd,(long)(uintptr_t)b,sizeof(b)))>0) if(p9_write(b,(size_t)r)!=r) {r=-1;break;}}
    p9_call(P9_SYS_CLOSE,fd,0,0);if(r<0) puts9("read failed\n");return r<0;
}
int shell_main(int argc,char **argv,char **envp) {
    const char *cmd=P9_COMMAND;
    if(equal9(cmd,"ls")) {int e=0,list=1,i=1;if(argc>1 && equal9(argv[1],"-a")) {list=2;++i;}if(i==argc)return filecmd(".",list);for(;i<argc;++i)e|=filecmd(argv[i],list);return e;}
    if(equal9(cmd,"cat")) {int e=0;for(int i=argc==1?0:1;i<argc;++i) {if(i && !equal9(argv[i],"-"))e|=filecmd(argv[i],0);else {char b[512];long n;int tty=p9_call(P9_SYS_ISATTY,0,0,0)==1;while((n=p9_read(b,sizeof(b)))>0) {if(tty && b[0]==4)break;if(p9_write(b,n)!=n)return 1;}if(n<0)e=1;}}return e;}
    if(equal9(cmd,"pwd")) {char b[256];if(p9_call(P9_SYS_GETCWD,(long)(uintptr_t)b,sizeof(b),0)<0)return 1;puts9(b);puts9("\n");return 0;}
    if(equal9(cmd,"uname")) {puts9(argc>1 && equal9(argv[1],"-m")?"amd64\n":argc>1 && equal9(argv[1],"-r")?"0.8b\n":argc>1 && equal9(argv[1],"-a")?"Project9 0.8b amd64\n":"Project9\n");return 0;}
    if(equal9(cmd,"echo")) {for(int i=1;i<argc;++i) {if(i>1)puts9(" ");puts9(argv[i]);}puts9("\n");return 0;}
    if(equal9(cmd,"env")) {for(;*envp;++envp) {puts9(*envp);puts9("\n");}return 0;}
    if(equal9(cmd,"uptime")) {number9((uint64_t)p9_call(P9_SYS_UPTIME,0,0,0)/1000000000);puts9(" seconds\n");return 0;}
    if(equal9(cmd,"free")) {struct p9_meminfo m;if(p9_call(P9_SYS_MEMINFO,(long)(uintptr_t)&m,0,0)<0)return 1;number9(m.available/1024);puts9(" KiB available / ");number9(m.total/1024);puts9(" KiB managed\n");return 0;}
    if(equal9(cmd,"pid")) {number9((uint64_t)p9_call(P9_SYS_GETPID,0,0,0));puts9("\n");return 0;}
    if(equal9(cmd,"bootmode")) {puts9(p9_call(P9_SYS_BOOTMODE,0,0,0)?"single-user\n":"normal\n");return 0;}
    if(equal9(cmd,"clear")) {puts9("\033[2J\033[H");return 0;}
    if(equal9(cmd,"true"))return 0;
    if(equal9(cmd,"false"))return 1;
    return 1;
}
