/* SPDX-License-Identifier: ISC */
#include "../../user/sh.h"
int shell_main(void) {
    char *argv[]={"sh",0},*env[]={"PATH=/bin:/sbin","HOME=/root","TERM=vt100",0};
    long pid=p9_call(P9_SYS_FORK,0,0,0);
    if(pid<0)return 1;
    if(!pid){p9_call(P9_SYS_EXECVE,(long)(uintptr_t)"/bin/sh",(long)(uintptr_t)argv,(long)(uintptr_t)env);return 127;}
    uint32_t status;
    if(p9_call(P9_SYS_WAITPID,pid,(long)(uintptr_t)&status,0)!=pid)return 1;
    return status?1:0;
}
