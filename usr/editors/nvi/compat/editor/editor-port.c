#include "editor-port.h"
#include <string.h>
#include <stdarg.h>
#include <ctype.h>
#include <signal.h>
#include <sys/file.h>
#include <err.h>
#include <libgen.h>
#include <resolv.h>

static const char *program = "nvi";
const char *getprogname(void) { return program; }
void setprogname(const char *s) { const char *p = strrchr(s, '/'); program = p ? p + 1 : s; }

int asprintf(char **out, const char *fmt, ...)
{
    va_list ap;
    *out = NULL;
    va_start(ap, fmt);
    int n = vsnprintf(NULL, 0, fmt, ap);
    va_end(ap);
    if(n < 0) return -1;
    char *p = malloc((size_t)n + 1);
    if(!p) return -1;
    va_start(ap, fmt);
    int r = vsnprintf(p, (size_t)n + 1, fmt, ap);
    va_end(ap);
    if(r != n){ free(p); return -1; }
    *out = p;
    return n;
}

static void report(int syserr, const char *fmt, va_list ap)
{
    int e = errno;
    fprintf(stderr, "%s: ", program);
    if(fmt){ vfprintf(stderr, fmt, ap); if(syserr) fputs(": ", stderr); }
    if(syserr) fputs(strerror(e), stderr);
    fputc('\n', stderr);
}
void warn(const char *f, ...) { va_list a; va_start(a,f); report(1,f,a); va_end(a); }
void warnx(const char *f, ...) { va_list a; va_start(a,f); report(0,f,a); va_end(a); }
void err(int n,const char *f, ...) { va_list a; va_start(a,f); report(1,f,a); va_end(a); exit(n); }
void errx(int n,const char *f, ...) { va_list a; va_start(a,f); report(0,f,a); va_end(a); exit(n); }
#ifdef __project9__
char *basename(char *p) { if(!p || !*p) return "."; char *e=p+strlen(p); while(e>p+1 && e[-1]=='/') *--e=0; char *s=strrchr(p,'/'); return s && s[1] ? s+1 : p; }
char *dirname(char *p) { if(!p || !*p) return "."; char *e=p+strlen(p); while(e>p+1 && e[-1]=='/') *--e=0; char *s=strrchr(p,'/'); if(!s) return "."; while(s>p && s[-1]=='/') --s; if(s==p) return "/"; *s=0; return p; }
char *strsignal(int sig) { static char buf[32]; snprintf(buf,sizeof(buf),"signal %d",sig); return buf; }
extern int filelock(int,int);
extern int filetruncate(int,int);
extern int p9_db_fsync(int);
int flock(int fd,int op) { int r=filelock(fd,op); if(r<0){ errno=-r; return -1; } return 0; }
int ftruncate(int fd,off_t n) { int r=filetruncate(fd,n); if(r<0){ errno=r==-1?EIO:-r; return -1; } return 0; }
int fsync(int fd) { return p9_db_fsync(fd); }
#endif

static const char b64[]="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
int b64_ntop(const unsigned char *s,size_t n,char *o,size_t cap)
{
    size_t j=0;
    for(size_t i=0;i<n;){
        size_t rem=n-i;
        unsigned v=(unsigned)s[i++]<<16;
        if(rem>1) v|=(unsigned)s[i++]<<8;
        if(rem>2) v|=s[i++];
        if(cap-j<5) return -1;
        o[j++]=b64[(v>>18)&63]; o[j++]=b64[(v>>12)&63];
        o[j++]=rem>1?b64[(v>>6)&63]:'='; o[j++]=rem>2?b64[v&63]:'=';
    }
    if(j>=cap) return -1;
    o[j]=0;
    return j;
}
int b64_pton(const char *s,unsigned char *o,size_t cap)
{
    unsigned v=0, count=0, pad=0; size_t j=0; int ended=0;
    for(;*s;s++){
        if(isspace((unsigned char)*s)) continue;
        if(ended) return -1;
        if(*s=='='){ if(count<2) return -1; pad++; v<<=6; }
        else { const char *p=strchr(b64,*s); if(!p || pad) return -1; v=(v<<6)|(unsigned)(p-b64); }
        if(++count==4){
            if(pad>2 || (pad==1 && (v&255)) || (pad==2 && (v&65535)) || cap-j<3-pad) return -1;
            o[j++]=v>>16; if(pad<2) o[j++]=v>>8; if(!pad) o[j++]=v;
            ended=pad!=0; count=0; v=0;
        }
    }
    return count ? -1 : (int)j;
}
