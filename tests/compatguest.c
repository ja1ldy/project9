/* SPDX-License-Identifier: ISC */
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <unistd.h>
#include <dirent.h>
#include <setjmp.h>
#include <math.h>
#include <stdio.h>
#include <limits.h>
#include <fcntl.h>
#include <sys/wait.h>
#define CHECK(x) do{if(!(x)){puts("compatguest: failed: " #x);return 1;}}while(0)
static jmp_buf jb;
static void jump(void){longjmp(jb,7);}
int main(int argc,char **argv,char **env){
    if(argc==2&&!strcmp(argv[1],"fdcheck")){return fcntl(20,F_GETFD)==-1&&errno==EBADF&&fcntl(21,F_GETFD)==0?0:1;}
    CHECK(argc==2&&!strcmp(argv[1],"check")&&env==environ&&getenv("PATH"));
    CHECK(setenv("P9TEST","first",1)==0&&!strcmp(getenv("P9TEST"),"first"));
    CHECK(setenv("P9TEST","second",0)==0&&!strcmp(getenv("P9TEST"),"first"));
    CHECK(setenv("P9TEST","third",1)==0&&!strcmp(getenv("P9TEST"),"third")&&unsetenv("P9TEST")==0&&!getenv("P9TEST"));
    char *e;CHECK(strtol(" -0x2a!",&e,0)==-42&&*e=='!');errno=0;CHECK(strtoll("999999999999999999999999999",&e,10)==LLONG_MAX&&errno==ERANGE);
    errno=0;CHECK(strtoull("-18446744073709551616",&e,10)==ULLONG_MAX&&errno==ERANGE);
    CHECK(isalpha('a')&&!isalpha('7')&&toupper('z')=='Z'&&isxdigit('f')&&!isxdigit('g'));
    char fmt[40];CHECK(snprintf(fmt,sizeof fmt,"%#08x %.3s %lld",42,"abcdef",-9223372036854775807LL)==33&&!strcmp(fmt,"0x00002a abc -9223372036854775807"));
    char b[10];CHECK(strlcpy(b,"abcdef",sizeof b)==6&&strlcat(b,"ghi",sizeof b)==9&&!strcmp(b,"abcdefghi"));
    char *s=strdup(b);CHECK(s&&!strcmp(s,b));free(s);CHECK(strstr(b,"def")==b+3&&strrchr(b,'i')==b+8);
    char *opts[]={"test","-ab","value","--",0};optind=0;CHECK(getopt(4,opts,"ab:")=='a'&&getopt(4,opts,"ab:")=='b'&&!strcmp(optarg,"value")&&getopt(4,opts,"ab:")==-1);
    DIR *dir=opendir("/bin");CHECK(dir);struct dirent *d;int found=0;while((d=readdir(dir)))if(!strcmp(d->d_name,"sh"))found=1;CHECK(found&&closedir(dir)==0);CHECK(opendir("/hello")==0&&errno==ENOTDIR);
    CHECK(access("/bin/sh",R_OK|X_OK)==0&&access("/hello",X_OK)==-1&&access("/missing",F_OK)==-1);
    int f=open("/hello",O_RDONLY);CHECK(f>=0&&fcntl(f,F_GETFL)==O_RDONLY);CHECK(fcntl(f,F_DUPFD_CLOEXEC,20)==20&&fcntl(20,F_GETFD)==FD_CLOEXEC&&fcntl(f,F_DUPFD,21)==21);CHECK(close(f)==0);
    pid_t child=fork();CHECK(child>=0);if(!child){char *av[]={"p9-compattest","fdcheck",0};execve("/usr/libexec/p9-compattest",av,environ);_exit(2);}int status;CHECK(waitpid(child,&status,0)==child&&status==0&&fcntl(20,F_GETFD)==FD_CLOEXEC&&close(20)==0&&close(21)==0);
    int j=setjmp(jb);if(!j)jump();CHECK(j==7);
    volatile double x=9.0,y=-3.75,z=2.5;CHECK(sqrt(x)==3.0&&fabs(y)==3.75&&floor(y)==-4&&ceil(y)==-3&&trunc(y)==-3&&fmod(x,z)==1.5&&copysign(1,y)==-1);
    CHECK(isnan(sqrt(-x))&&isnan(fmod(x,0.0))&&isinf(sqrt(INFINITY)));
    puts("compatguest: native crt environment strings getopt dirent setjmp libm PASS");return 0;
}
