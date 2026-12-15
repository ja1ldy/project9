/* SPDX-License-Identifier: ISC */
#include "../../user/sh.h"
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
static void diskname(unsigned d) {puts9(d<2?"wd":"sd");number9(d<2?d:d-2);}
static int diskid(const char *s) {
    for(unsigned d=0;d<6;++d){char name[4]={d<2?'w':'s','d',(char)('0'+(d<2?d:d-2)),0};if(equal9(s,name))return (int)d;}
    return -1;
}
static void install(int automatic) {
    char buf[64];
    puts9("\nDetected installation targets (MiB):\n");
    for(unsigned d=0;d<6;++d){long n=p9_call(P9_SYS_INSTALL,P9_INSTALL_QUERY,d,0);if(n>=0){diskname(d);puts9(": ");number9((uint64_t)n);puts9("\n");}}
    int disk=-1;
    if(automatic){
        long fd=p9_call(P9_SYS_OPEN,(long)(uintptr_t)"/install.conf",0,0);
        if(fd<0){puts9("No /install.conf found. No disks modified.\n");return;}
        long n=p9_call(P9_SYS_READ,fd,(long)(uintptr_t)buf,sizeof(buf)-1);
        p9_call(P9_SYS_CLOSE,fd,0,0);
        /* Deliberately narrow local response-file format. */
        if(n!=23 || buf[0]!='d'||buf[1]!='i'||buf[2]!='s'||buf[3]!='k'||buf[4]!='='||buf[8]!='\n'){
            puts9("Invalid /install.conf; expected disk=wd1 and confirm=ERASE on separate lines.\n");return;
        }
        buf[n]=0;buf[8]=0;
        if(!equal9(buf+9,"confirm=ERASE\n")){puts9("Autoinstall confirmation missing.\n");return;}
        disk=diskid(buf+5);
        if(disk<0){puts9("Unknown autoinstall target.\n");return;}
        puts9("Autoinstall explicitly configured for ");diskname((unsigned)disk);puts9("\n");
    }else{
        puts9("Target disk (or return to cancel): ");
        if(!line(buf,sizeof(buf))||!buf[0])return;
        disk=diskid(buf);if(disk<0){puts9("Unknown disk.\n");return;}
        puts9("This will overwrite the first 24 MiB of ");diskname((unsigned)disk);
        puts9(". Use ONLY a spare disk. Existing data may be lost even with an empty MBR.\nType ERASE to continue: ");
        if(!line(buf,sizeof(buf))||!equal9(buf,"ERASE")){puts9("Cancelled.\n");return;}
    }
    long r=p9_call(P9_SYS_INSTALL,P9_INSTALL_BEGIN,disk,P9_INSTALL_CONFIRM);
    if(r<0){puts9("Target refused (must be writable, >=24 MiB, with empty MBR and boundary sectors).\n");return;}
    puts9("Installing base system: ");unsigned last=0;
    do {r=p9_call(P9_SYS_INSTALL,P9_INSTALL_STEP,disk,P9_INSTALL_CONFIRM);
        if(r>0){unsigned percent=(unsigned)((uint64_t)r*100/P9_RD_SECTORS);if(percent/10>last){last=percent/10;number9(last*10);puts9("% ");}}
    } while(r>0);
    if(r<0){puts9("\nInstallation failed; target may be partly written.\n");return;}
    puts9("100%\nInstallation complete. Remove installer media and reboot.\n");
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
    puts9("\nWelcome to the Project9/amd64 0.13a installation program.\n");
    for(;;){
        puts9("(I)nstall, (U)pgrade, (A)utoinstall or (S)hell? ");
        if(!line(buf,sizeof(buf)))continue;
        if(equal9(buf,"i")||equal9(buf,"I"))install(0);
        else if(equal9(buf,"s")||equal9(buf,"S")){puts9("RAM rescue shell; exit returns to installer.\n");run_shell(1);}
        else if(equal9(buf,"u")||equal9(buf,"U"))puts9("Upgrade is not implemented. No disks modified.\n");
        else if(equal9(buf,"a")||equal9(buf,"A"))install(1);
        else puts9("Choose I, U, A or S.\n");
    }
}
int shell_main(void) {
    long mode=p9_call(P9_SYS_BOOTMODE,0,0,0);
    if(mode==P9_RD_MODE)installer();
    struct p9_stat st;
    int desktop=p9_call(P9_SYS_STAT,(long)(uintptr_t)"/etc/p9-desktop",(long)(uintptr_t)&st,0)==0;
    if(desktop)puts9("\n\nProject9/amd64 0.13a\n");
    return run_shell(desktop || mode==1);
}
