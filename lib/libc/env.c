/* SPDX-License-Identifier: ISC */
#include "stdlib.h"
#include "string.h"
#include "p9libc.h"
char **environ;
static char **owned_env;
static size_t count(void){size_t n=0;if(environ)while(environ[n])++n;return n;}
static int valid(const char *s){return s&&*s&&!strchr(s,'=');}
static int match(const char *s,const char *name,size_t n){return !strncmp(s,name,n)&&s[n]=='=';}
char *getenv(const char *name){if(!valid(name))return 0;size_t n=strlen(name);for(size_t i=0;environ&&environ[i];++i)if(match(environ[i],name,n))return environ[i]+n+1;return 0;}
char *strndup(const char *s,size_t n){n=strnlen(s,n);char *p=malloc(n+1);if(p){memcpy(p,s,n);p[n]=0;}return p;}
char *strdup(const char *s){return strndup(s,strlen(s));}
void *reallocarray(void *p,size_t n,size_t sz){if(sz&&n>SIZE_MAX/sz){errno=ENOMEM;return 0;}return realloc(p,n*sz);}
/* Duplicate inherited strings on first mutation; later updates own all entries. */
static int take(void){if(environ==owned_env&&owned_env)return 1;size_t n=count();char **v=calloc(n+1,sizeof(*v));if(!v)return 0;
    for(size_t i=0;i<n;++i)if(!(v[i]=strdup(environ[i]))){while(i)free(v[--i]);free(v);return 0;}
    environ=owned_env=v;return 1;}
int setenv(const char *name,const char *value,int overwrite){if(!valid(name)||!value){errno=EINVAL;return -1;}if(!overwrite&&getenv(name))return 0;if(!take())return -1;
    size_t n=strlen(name),m=strlen(value),i=0,c=count();if(m>SIZE_MAX-n-2){errno=ENOMEM;return -1;}char *p=malloc(n+m+2);if(!p)return -1;
    memcpy(p,name,n);p[n]='=';memcpy(p+n+1,value,m+1);
    while(i<c&&!match(environ[i],name,n))++i;
    if(i==c){char **v=reallocarray(owned_env,c+2,sizeof(*v));if(!v){free(p);return -1;}environ=owned_env=v;v[c+1]=0;}else free(environ[i]);environ[i]=p;return 0;}
int unsetenv(const char *name){if(!valid(name)){errno=EINVAL;return -1;}if(!take())return -1;size_t n=strlen(name),j=0;
    for(size_t i=0;environ[i];++i)if(match(environ[i],name,n))free(environ[i]);else environ[j++]=environ[i];
    environ[j]=0;return 0;}
_Noreturn void exit(int status){_exit(status);}
/* Copy the value into the owned environment, like setenv. */
int putenv(char *s){if(!s){errno=EINVAL;return -1;}char *eq=strchr(s,'=');if(!eq)return unsetenv(s);char *name=strndup(s,(size_t)(eq-s));if(!name)return -1;int r=setenv(name,eq+1,1);free(name);return r;}
