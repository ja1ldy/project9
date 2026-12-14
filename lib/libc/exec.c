/* SPDX-License-Identifier: ISC */
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <stdarg.h>
int usleep(unsigned us){struct timespec ts={us/1000000,(long)(us%1000000)*1000};return nanosleep(&ts,0);}
int getdtablesize(void){return (int)sysconf(_SC_OPEN_MAX);}
static int attempt(const char *path,char *const av[]){if(access(path,X_OK)<0)return -1;execve(path,av,environ);if(errno==ENOEXEC){char *args[25]={"/bin/ksh",(char *)path};unsigned n=2;for(unsigned i=1;av[i];++i){if(n>=24){errno=E2BIG;return -1;}args[n++]=av[i];}execve(args[0],args,environ);}return -1;}
int execvp(const char *name,char *const av[]){if(!name||!*name||!av||!av[0]){errno=EINVAL;return -1;}if(strchr(name,'/'))return attempt(name,av);const char *p=getenv("PATH");if(!p)p="/bin:/sbin:/usr/X11/bin";int denied=0;while(1){size_t n=strcspn(p,":");char path[256];size_t m=strlen(name);if(n+m+2<=sizeof path){if(n){memcpy(path,p,n);path[n++]='/';}memcpy(path+n,name,m+1);attempt(path,av);if(errno==EACCES)denied=1;else if(errno!=ENOENT&&errno!=ENOEXEC&&errno!=ENOTDIR)return -1;}p+=strcspn(p,":");if(!*p)break;++p;}errno=denied?EACCES:ENOENT;return -1;}
int execl(const char *path,const char *arg,...){char *av[25];unsigned n=0;va_list ap;va_start(ap,arg);while(arg&&n<24){av[n++]=(char *)arg;arg=va_arg(ap,const char *);}va_end(ap);if(arg){errno=E2BIG;return -1;}av[n]=0;return execve(path,av,environ);}
