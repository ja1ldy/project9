/* SPDX-License-Identifier: ISC */
#include "../../user/sh.h"
#include "../../user/rc.h"
#include "ramdisk.h"
#include "p9tty.h"
static int run_shell(int native) {
    char *kargv[]={"ksh","-i",0},*kenv[]={"PATH=/bin:/sbin:/usr/X11/bin","HOME=/root","TERM=vt100","SHELL=/bin/ksh","PS1=# ",0};
    struct termios saved;
    long have_tty=p9_call(P9_SYS_TTYCTL,0,P9_TTY_GET,(long)(uintptr_t)&saved)==0;
    long fg=p9_call(P9_SYS_TTYCTL,0,P9_TTY_GETPGRP,0);
    char *argv[]={"sh",0},*env[]={"PATH=/bin:/sbin","HOME=/root","TERM=vt100",0};
    long pid=p9_call(P9_SYS_FORK,0,0,0);
    if(pid<0)return 1;
    if(!pid){
        if(native && have_tty){
            struct termios t=saved;
            t.c_iflag=ICRNL;t.c_oflag=OPOST|ONLCR;t.c_lflag=ICANON|ECHO|ECHOE|ISIG;
            t.c_cc[VINTR]=3;t.c_cc[VQUIT]=28;t.c_cc[VSUSP]=26;t.c_cc[VMIN]=1;t.c_cc[VTIME]=0;
            p9_call(P9_SYS_TTYCTL,0,P9_TTY_SETFLUSH,(long)(uintptr_t)&t);
        }
        if(native)p9_call(P9_SYS_EXECVE,(long)(uintptr_t)"/bin/ksh",(long)(uintptr_t)kargv,(long)(uintptr_t)kenv);
        if(native)p9_call(P9_SYS_EXECVE,(long)(uintptr_t)"/bin/p9sh",(long)(uintptr_t)argv,(long)(uintptr_t)env);
        p9_call(P9_SYS_EXECVE,(long)(uintptr_t)"/bin/sh",(long)(uintptr_t)argv,(long)(uintptr_t)env);
        p9_call(P9_SYS_EXIT,127,0,0);return 127;
    }
    uint32_t status;
    for(;;){
        long done=p9_call(P9_SYS_WAITPID,-1,(long)(uintptr_t)&status,0);
        if(done==pid){
            if(fg>0)p9_call(P9_SYS_TTYCTL,0,P9_TTY_SETPGRP,fg);
            if(have_tty)p9_call(P9_SYS_TTYCTL,0,P9_TTY_SETFLUSH,(long)(uintptr_t)&saved);
            return status?1:0;
        }
        if(done<0 && done!=-4)return 1;
    }
}
static int line(char *buf,size_t size) {
    size_t pos=0;char ch;int overflow=0;
    for(;;){long n=p9_read(&ch,1);if(n<=0)return 0;
        if(ch=='\n'){buf[pos]=0;return !overflow;}
        if(pos+1<size)buf[pos++]=ch;else overflow=1;
    }
}
static void install(int automatic) {
    char *argv[]={"install",automatic==2?"-F":automatic?"-a":0,0};
    char *env[]={"PATH=/bin:/sbin","HOME=/root","TERM=vt100",0};
    long pid=p9_call(P9_SYS_FORK,0,0,0);
    if(pid<0){puts9("Cannot start installer.\n");return;}
    if(!pid){
        p9_call(P9_SYS_EXECVE,(long)(uintptr_t)"/sbin/install",(long)(uintptr_t)argv,(long)(uintptr_t)env);
        puts9("Cannot execute /sbin/install.\n");p9_call(P9_SYS_EXIT,127,0,0);return;
    }
    uint32_t status;
    for(;;){long done=p9_call(P9_SYS_WAITPID,-1,(long)(uintptr_t)&status,0);if(done==pid||(done<0&&done!=-4))return;}
}
static _Noreturn void installer(void) {
    char buf[32];
    struct termios t;
    if(p9_call(P9_SYS_TTYCTL,0,P9_TTY_GET,(long)(uintptr_t)&t)==0){
        t.c_iflag=ICRNL;
        t.c_lflag=ICANON|ECHO|ECHOE;
        t.c_oflag=OPOST|ONLCR;
        p9_call(P9_SYS_TTYCTL,0,P9_TTY_SETFLUSH,(long)(uintptr_t)&t);
    }
    puts9("\nWelcome to the Project9/amd64 0.14c installation program.\n");
    puts9("Choose F for experimental full-capacity installation.\n");
    for(;;){
        puts9("(I)nstall, (U)pgrade, (A)utoinstall or (S)hell? ");
        if(!line(buf,sizeof(buf)))continue;
        if(equal9(buf,"i")||equal9(buf,"I"))install(0);
        else if(equal9(buf,"f")||equal9(buf,"F"))install(2);
        else if(equal9(buf,"s")||equal9(buf,"S")){puts9("RAM rescue shell; exit returns to installer.\n");run_shell(1);}
        else if(equal9(buf,"u")||equal9(buf,"U"))puts9("Upgrade is not implemented. No disks modified.\n");
        else if(equal9(buf,"a")||equal9(buf,"A"))install(1);
        else puts9("Choose I, F, U, A or S.\n");
    }
}
int shell_main(void) {
    long mode=p9_call(P9_SYS_BOOTMODE,0,0,0);
    if(mode==P9_RD_MODE)installer();
    struct p9_stat st;
    int desktop=p9_call(P9_SYS_STAT,(long)(uintptr_t)"/etc/p9-desktop",(long)(uintptr_t)&st,0)==0;
    if(desktop)puts9("\n\nProject9/amd64 0.14c\n");
    int installed=rc_installed();
    if(installed && rc_run("start",0)!=0)puts9("rc: startup failed; continuing to console shell\n");
    int result=run_shell(desktop || mode==1);
    if(installed && rc_run("stop",0)!=0)puts9("rc: shutdown failed\n");
    return result;
}
