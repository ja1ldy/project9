/* SPDX-License-Identifier: ISC */
#include "sh.h"
/* temporary shell until the native pksh port */
int shell_main(void) {
    char line[128],history[128]={0},*argv[17];
    char *env[]={"PATH=/bin:/sbin","HOME=/root","TERM=vt100",0};
    puts9("\n\nProject9/amd64 0.9a\n");
    for(;;) {
        puts9("# ");size_t n=0,cursor=0;int overflow=0;unsigned esc=0;
        for(;;) {
            char c;long r=p9_read(&c,1);
            if(r!=1) return r==0?0:1;
            if(c==27) {esc=1;continue;}
            if(esc==1) {esc=c=='['?2:0;continue;}
            if(esc==2) {esc=0;
                if(c=='D' && cursor) {--cursor;puts9("\b");}
                else if(c=='C' && cursor<n) {p9_write(line+cursor,1);++cursor;}
                else if(c=='H') {while(cursor) {--cursor;puts9("\b");}}
                else if(c=='F') {p9_write(line+cursor,n-cursor);cursor=n;}
                else if(c=='A' || c=='B') {while(cursor) {--cursor;puts9("\b");}for(size_t i=0;i<n;++i)puts9(" ");for(size_t i=0;i<n;++i)puts9("\b");n=0;if(c=='A')while(history[n]) {line[n]=history[n];++n;}p9_write(line,n);cursor=n;overflow=0;}
                continue;
            }
            if(c==1) {while(cursor) {--cursor;puts9("\b");}continue;}
            if(c==5) {p9_write(line+cursor,n-cursor);cursor=n;continue;}
            if(c=='\n') {puts9("\n");break;}
            if(c==3) {puts9("^C\n");n=0;overflow=0;break;}
            if(c==4 && !n) {puts9("\n");return 0;}
            if(c==8 || c==127) {if(cursor) {--cursor;--n;for(size_t i=cursor;i<n;++i)line[i]=line[i+1];puts9("\b");p9_write(line+cursor,n-cursor);puts9(" ");for(size_t i=cursor;i<=n;++i)puts9("\b");}continue;}
            if(c>=32 && c<127) {if(n<sizeof(line)-1 && !overflow) {for(size_t i=n;i>cursor;--i)line[i]=line[i-1];line[cursor]=c;++n;p9_write(line+cursor,n-cursor);++cursor;for(size_t i=cursor;i<n;++i)puts9("\b");} else overflow=1;}
        }
        if(overflow) {puts9("line too long\n");continue;}
        line[n]=0;if(n)for(size_t i=0;i<=n;++i)history[i]=line[i];int argc=split9(line,argv,16);
        if(argc<0) {puts9("too many arguments\n");continue;}
        if(!argc) continue;
        argv[argc]=0;
        if(equal9(argv[0],"cd")) {if(argc>2 || p9_call(P9_SYS_CHDIR,(long)(uintptr_t)(argc==2?argv[1]:"/root"),0,0)<0) puts9("cd: cannot change directory\n");continue;}
        char path[256];unsigned pos=0,slash=0;
        for(unsigned i=0;argv[0][i];++i) if(argv[0][i]=='/') slash=1;
        if(!slash) {const char *s="/bin/";while(*s)path[pos++]=*s++;}
        for(unsigned i=0;argv[0][i];++i) path[pos++]=argv[0][i];
        path[pos]=0;
        long result=p9_call(P9_SYS_RUN,(long)(uintptr_t)path,(long)(uintptr_t)argv,(long)(uintptr_t)env);
        if(result<0 && !slash){const char *s="/sbin/";pos=0;while(*s)path[pos++]=*s++;for(unsigned i=0;argv[0][i];++i)path[pos++]=argv[0][i];path[pos]=0;result=p9_call(P9_SYS_RUN,(long)(uintptr_t)path,(long)(uintptr_t)argv,(long)(uintptr_t)env);}
        if(result<0) {puts9(argv[0]);puts9(": cannot execute\n");}
        else if(result) {puts9("status ");number9((uint64_t)result);puts9("\n");}
    }
}
