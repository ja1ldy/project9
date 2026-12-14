/* SPDX-License-Identifier: ISC */
#include "sh.h"
/* a small native bootstrap command interpreter, not pksh or a POSIX shell */
static void filecmd(const char *path,int list) {
    long fd=p9_call(P9_SYS_OPEN,(long)(uintptr_t)path,0,0);
    if(fd<0) {puts9("cannot open\n");return;}
    long r;
    if(list) {
        struct p9_dirent d;
        while((r=p9_call(P9_SYS_READDIR,fd,(long)(uintptr_t)&d,0))>0) {puts9(d.name);puts9("\n");}
    } else {
        char buf[512];
        while((r=p9_call(P9_SYS_READ,fd,(long)(uintptr_t)buf,sizeof(buf)))>0) p9_write(buf,(size_t)r);
    }
    if(r<0) puts9("read failed\n");
    p9_call(P9_SYS_CLOSE,fd,0,0);
}
int shell_main(void) {
    char line[128],*argv[16];
    if(p9_call(P9_SYS_ISATTY,0,0,0)!=1 || p9_call(P9_SYS_READ,1,0,1)!=-9 ||
       p9_call(P9_SYS_READ,0,0,1)!=-14 || p9_call(P9_SYS_READ,0,(long)(uintptr_t)"ro",1)!=-14 ||
       p9_call(P9_SYS_MEMINFO,0,0,0)!=-14) return 1;
    puts9("\n\nProject9/amd64 0.7 bootstrap shell\nType 'help' for commands.\n");
    for(;;) {
        puts9("# ");size_t n=0;int overflow=0;
        for(;;) {
            char c;long r=p9_read(&c,1);
            if(r!=1) return r==0?0:1;
            if(c=='\n') {puts9("\n");break;}
            if(c==3) {puts9("^C\n");n=0;overflow=0;break;}
            if(c==4 && !n) {puts9("\n");return 0;}
            if(c==8 || c==127) {if(n) {--n;puts9("\b \b");}continue;}
            if(c>=32 && c<127) {if(n<sizeof(line)-1 && !overflow) {line[n++]=c;p9_write(&c,1);} else overflow=1;}
        }
        if(overflow) {puts9("line too long\n");continue;}
        line[n]=0;int argc=split9(line,argv,16);
        if(argc<0) {puts9("too many arguments\n");continue;}
        if(!argc) continue;
        if(equal9(argv[0],"exit")) return 0;
        if(equal9(argv[0],"help")) puts9("help uname echo uptime free pid bootmode ls cat exit\n");
        else if(equal9(argv[0],"uname")) puts9(argc>1 && equal9(argv[1],"-m")?"amd64\n":"Project9/amd64 0.7\n");
        else if(equal9(argv[0],"echo")) {for(int i=1;i<argc;++i) {if(i>1) puts9(" ");puts9(argv[i]);}puts9("\n");}
        else if(equal9(argv[0],"uptime")) {number9((uint64_t)p9_call(P9_SYS_UPTIME,0,0,0)/1000000000);puts9(" seconds\n");}
        else if(equal9(argv[0],"free")) {struct p9_meminfo m;if(p9_call(P9_SYS_MEMINFO,(long)(uintptr_t)&m,0,0)==0) {number9(m.available/1024);puts9(" KiB available / ");number9(m.total/1024);puts9(" KiB managed\n");}else puts9("memory query failed\n");}
        else if(equal9(argv[0],"pid")) {number9((uint64_t)p9_call(P9_SYS_GETPID,0,0,0));puts9("\n");}
        else if(equal9(argv[0],"bootmode")) puts9(p9_call(P9_SYS_BOOTMODE,0,0,0)?"single-user\n":"normal\n");
        else if(equal9(argv[0],"ls")) filecmd(argc>1?argv[1]:"/",1);
        else if(equal9(argv[0],"cat")) {if(argc==2) filecmd(argv[1],0);else puts9("usage: cat /file\n");}
        else puts9("unknown command\n");
    }
}
