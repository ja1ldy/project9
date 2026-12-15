/* SPDX-License-Identifier: ISC */
#include <pwd.h>
#include "syscall.h"
#include <grp.h>
#include <unistd.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
int mkstemp(char *s){size_t n=s?strlen(s):0;if(n<6||strcmp(s+n-6,"XXXXXX")){errno=EINVAL;return -1;}
    static const char chars[]="abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
    for(unsigned i=0;i<64;++i){uint8_t b[6];for(unsigned j=0;j<6;++j){unsigned tries=0;do{if(++tries>64){errno=EAGAIN;memcpy(s+n-6,"XXXXXX",6);return -1;}if(getentropy(b+j,1)<0){memcpy(s+n-6,"XXXXXX",6);return -1;}}while(b[j]>=248);s[n-6+j]=chars[b[j]%62];}
        int fd=open(s,O_RDWR|O_CREAT|O_EXCL,0600u);if(fd>=0)return fd;if(errno!=EEXIST)break;}
    memcpy(s+n-6,"XXXXXX",6);return -1;}
/* Single-user platform: identities cannot be changed. Not multiuser security. */
uid_t getuid(void){return 0;}uid_t geteuid(void){return 0;}gid_t getgid(void){return 0;}gid_t getegid(void){return 0;}
static int onlyroot(unsigned a){if(a==0||a==UINT32_MAX)return 0;errno=EPERM;return -1;}
int setuid(uid_t u){if(u){errno=EPERM;return -1;}return 0;}int seteuid(uid_t u){return setuid(u);}int setgid(gid_t g){return setuid(g);}int setegid(gid_t g){return setgid(g);}
int setreuid(uid_t a,uid_t b){return onlyroot(a)||onlyroot(b)?-1:0;}int setregid(gid_t a,gid_t b){return setreuid(a,b);}int setresuid(uid_t a,uid_t b,uid_t c){return onlyroot(a)||onlyroot(b)||onlyroot(c)?-1:0;}int setresgid(gid_t a,gid_t b,gid_t c){return setresuid(a,b,c);}
int getgroups(int n,gid_t *g){if(n<0||(n&&!g)){errno=EINVAL;return -1;}return 0;}int setgroups(size_t n,const gid_t *g){(void)g;if(n){errno=EPERM;return -1;}return 0;}
/* Bounded text database readers; lookup records do not grant credentials. */
static FILE *pwfile;
static char pwbuf[512],grbuf[512];static struct passwd pw;static struct group gr;
static int record(FILE *f,char *buf,size_t cap){while(fgets(buf,(int)cap,f)){size_t n=strlen(buf);if(!n)continue;if(buf[n-1]=='\n')buf[--n]=0;else if(!feof(f)){int c;while((c=fgetc(f))!=EOF&&c!='\n'){}continue;}if(n&&buf[n-1]=='\r')buf[--n]=0;if(n&&buf[0]!='#')return 1;}return 0;}
static int fields(char *s,char **v,unsigned n){for(unsigned i=0;i<n;++i){v[i]=s;char *p=strchr(s,':');if(i==n-1)return !p;if(!p)return 0;*p=0;s=p+1;}return 0;}
static int idnum(const char *s,uint32_t *v){if(!*s)return 0;uint32_t n=0;while(*s){if(*s<'0'||*s>'9'||n>(UINT32_MAX-(unsigned)(*s-'0'))/10)return 0;n=n*10+(unsigned)(*s++-'0');}*v=n;return 1;}
static struct passwd *nextpw(FILE *f){char *v[7];uint32_t u,g;while(record(f,pwbuf,sizeof(pwbuf))){if(!fields(pwbuf,v,7)||!*v[0]||!idnum(v[2],&u)||!idnum(v[3],&g))continue;pw=(struct passwd){v[0],v[1],u,g,v[4],v[5],v[6]};return &pw;}return 0;}
static struct passwd *findpw(const char *name,uid_t uid){FILE *f=fopen("/etc/passwd","r");if(!f)return 0;struct passwd *p;while((p=nextpw(f))!=0){if(name?!strcmp(name,p->pw_name):uid==p->pw_uid)break;}fclose(f);return p;}
struct passwd *getpwnam(const char *n){return n?findpw(n,0):0;}struct passwd *getpwuid(uid_t u){return findpw(0,u);}
static int findpw_r(const char *name,uid_t uid,struct passwd *out,char *buf,size_t cap,struct passwd **result){
    if(!result)return EINVAL;
    *result=0;
    if(!out||!buf)return EINVAL;
    FILE *f=fopen("/etc/passwd","r");if(!f)return errno;
    char row[512],*v[7];uint32_t u,g;int error=0;
    while(record(f,row,sizeof(row))){
        if(!fields(row,v,7)||!*v[0]||!idnum(v[2],&u)||!idnum(v[3],&g))continue;
        if(name?strcmp(name,v[0]):uid!=u)continue;
        unsigned fields_to_copy[]={0,1,4,5,6};size_t need=0;
        for(unsigned i=0;i<5;++i)need+=strlen(v[fields_to_copy[i]])+1;
        if(need>cap){error=ERANGE;break;}
        char *dst[5];for(unsigned i=0;i<5;++i){size_t n=strlen(v[fields_to_copy[i]])+1;dst[i]=buf;memcpy(buf,v[fields_to_copy[i]],n);buf+=n;}
        *out=(struct passwd){dst[0],dst[1],u,g,dst[2],dst[3],dst[4]};*result=out;break;
    }
    if(ferror(f))error=EIO;
    if(fclose(f)<0&&!error)error=EIO;
    if(error)*result=0;
    return error;
}
int getpwuid_r(uid_t u,struct passwd *p,char *b,size_t n,struct passwd **r){return findpw_r(0,u,p,b,n,r);}
int getpwnam_r(const char *name,struct passwd *p,char *b,size_t n,struct passwd **r){if(!name){if(r)*r=0;return EINVAL;}return findpw_r(name,0,p,b,n,r);}
void endpwent(void){if(pwfile)fclose(pwfile);pwfile=0;}void setpwent(void){endpwent();pwfile=fopen("/etc/passwd","r");}
struct passwd *getpwent(void){if(!pwfile)setpwent();return pwfile?nextpw(pwfile):0;}
static char *members[17];
static struct group *findgr(const char *name,gid_t gid){FILE *f=fopen("/etc/group","r");if(!f)return 0;char *v[4];uint32_t g;struct group *p=0;while(record(f,grbuf,sizeof(grbuf))){if(!fields(grbuf,v,4)||!*v[0]||!idnum(v[2],&g)||(name?strcmp(name,v[0]):gid!=g))continue;unsigned n=0;char *save=0,*m=strtok_r(v[3],",",&save);while(m&&n<16){members[n++]=m;m=strtok_r(0,",",&save);}if(m)continue;members[n]=0;gr=(struct group){v[0],v[1],g,members};p=&gr;break;}fclose(f);return p;}
struct group *getgrnam(const char *n){return n?findgr(n,0):0;}struct group *getgrgid(gid_t g){return findgr(0,g);}
int gethostname(char *p,size_t n){if(!p||!n){errno=EINVAL;return -1;}int fd=open("/etc/hostname",O_RDONLY);if(fd<0)return -1;char buf[256];ssize_t k=read(fd,buf,sizeof(buf)-1);close(fd);if(k<0)return -1;while(k>0&&(buf[k-1]=='\n'||buf[k-1]=='\r'))--k;if((size_t)k>=n){errno=ENAMETOOLONG;return -1;}memcpy(p,buf,(size_t)k);p[k]=0;return 0;}
long sysconf(int n){switch(n){case _SC_PAGESIZE:return 4096;case _SC_OPEN_MAX:return 32;case _SC_CLK_TCK:return 100;case _SC_CHILD_MAX:return P9_PROC_MAX-1;default:errno=EINVAL;return -1;}}

char *getlogin(void){static char name[]="root";return name;}
size_t confstr(int n,char *p,size_t cap){static const char path[]="/bin:/sbin:/usr/bin:/usr/sbin";if(n!=_CS_PATH){errno=EINVAL;return 0;}if(p&&cap)strlcpy(p,path,cap);return sizeof(path);}
int nice(int n){if(!n)return 0;errno=ENOTSUP;return -1;}
