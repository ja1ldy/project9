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
    if(equal9(cmd,"uname")) {puts9(argc>1 && equal9(argv[1],"-m")?"amd64\n":argc>1 && equal9(argv[1],"-r")?"0.10a\n":argc>1 && equal9(argv[1],"-a")?"Project9 0.10a amd64\n":"Project9\n");return 0;}
    if(equal9(cmd,"echo")) {for(int i=1;i<argc;++i) {if(i>1)puts9(" ");puts9(argv[i]);}puts9("\n");return 0;}
    if(equal9(cmd,"env")) {for(;*envp;++envp) {puts9(*envp);puts9("\n");}return 0;}
    if(equal9(cmd,"uptime")) {number9((uint64_t)p9_call(P9_SYS_UPTIME,0,0,0)/1000000000);puts9(" seconds\n");return 0;}
    if(equal9(cmd,"free")) {struct p9_meminfo m;if(p9_call(P9_SYS_MEMINFO,(long)(uintptr_t)&m,0,0)<0)return 1;number9(m.available/1024);puts9(" KiB available / ");number9(m.total/1024);puts9(" KiB managed\n");return 0;}
    if(equal9(cmd,"pid")) {number9((uint64_t)p9_call(P9_SYS_GETPID,0,0,0));puts9("\n");return 0;}
    if(equal9(cmd,"bootmode")) {puts9(p9_call(P9_SYS_BOOTMODE,0,0,0)?"single-user\n":"normal\n");return 0;}
    if(equal9(cmd,"clear")) {puts9("\033[2J\033[H");return 0;}
    if(equal9(cmd,"ps")) {struct p9_procinfo a[P9_PROC_MAX];long n=p9_call(P9_SYS_PS,(long)(uintptr_t)a,P9_PROC_MAX,0);if(n<0)return 1;puts9("pid ppid state\n");for(long i=0;i<n;++i){number9(a[i].pid);puts9(" ");number9(a[i].ppid);puts9(" ");number9(a[i].state);puts9("\n");}return 0;}
    if(equal9(cmd,"kill")) {if(argc!=2 && argc!=3)return 1;unsigned sig=15;if(argc==3){if(equal9(argv[1],"-9"))sig=9;else if(equal9(argv[1],"-0"))sig=0;else if(!equal9(argv[1],"-15"))return 1;}const char *s=argv[argc-1];unsigned pid=0;if(!*s)return 1;while(*s){if(*s<'0'||*s>'9'||pid>100000000)return 1;pid=pid*10+(unsigned)(*s++-'0');}return p9_call(P9_SYS_KILL,pid,sig,0)<0;}
    if(equal9(cmd,"shutdown")){if(argc!=3 || !equal9(argv[2],"now") || (!equal9(argv[1],"-p") && !equal9(argv[1],"-r"))){puts9("usage: shutdown -p|-r now\n");return 1;}long r=p9_call(P9_SYS_POWER,equal9(argv[1],"-p")?1:2,0,0);if(r<0)puts9("power operation unavailable\n");return r<0;}
    if(equal9(cmd,"halt")||equal9(cmd,"poweroff")||equal9(cmd,"reboot")){long r=p9_call(P9_SYS_POWER,equal9(cmd,"halt")?0:equal9(cmd,"poweroff")?1:2,0,0);if(r<0)puts9("power operation unavailable\n");return r<0;}
    if(equal9(cmd,"sync")){if(p9_call(P9_SYS_SYNC,0,0,0)<0){puts9("sync: failed\n");return 1;}return 0;}
    if(equal9(cmd,"true"))return 0;
    if(equal9(cmd,"false"))return 1;
    return 1;
}
