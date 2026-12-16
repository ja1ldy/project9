/* SPDX-License-Identifier: ISC */
#ifndef P9_RC_H
#define P9_RC_H
#include "sh.h"
static inline long rc_ptr(const void *p){return (long)(uintptr_t)p;}
static inline int rc_run(const char *action,const char *service){
    struct p9_stat st;
    if(p9_call(P9_SYS_STAT,rc_ptr("/etc/rc"),rc_ptr(&st),0)<0)return -1;
    char *argv[]={"ksh","/etc/rc",(char *)action,(char *)service,0};
    char *env[]={"PATH=/bin:/sbin:/usr/bin:/usr/sbin","HOME=/root","TERM=vt100",0};
    long pid=p9_call(P9_SYS_FORK,0,0,0);
    if(pid<0)return -1;
    if(!pid){p9_call(P9_SYS_EXECVE,rc_ptr("/bin/ksh"),rc_ptr(argv),rc_ptr(env));p9_call(P9_SYS_EXIT,127,0,0);return 127;}
    uint32_t status=0;long done;
    do{done=p9_call(P9_SYS_WAITPID,pid,rc_ptr(&status),0);}while(done==-4);
    return done==pid?(status?1:0):-1;
}
static inline int rc_installed(void){
    struct p9_stat st;
    return p9_call(P9_SYS_BOOTMODE,0,0,0)==0 && p9_call(P9_SYS_STAT,rc_ptr("/.p9-installed"),rc_ptr(&st),0)==0;
}
#endif
