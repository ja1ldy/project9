/* SPDX-License-Identifier: ISC */
#include <unistd.h>
#include <sys/wait.h>
#include <stdio.h>
int shell_main(void){
    char *script[]={"ksh","/etc/pksh-test.ksh",0};
    char *env[]={"PATH=/bin:/sbin","HOME=/root","TERM=vt100","PS1=# ",0};
    pid_t p=fork();if(p<0)return 1;if(!p){execve("/bin/ksh",script,env);_exit(127);}int st=-1;if(waitpid(p,&st,0)!=p||st){printf("pkshguest: child status %d\n",st);return 1;}
    puts("pkshguest: native ksh arithmetic functions substitutions pipelines and status PASS");return 0;
}
