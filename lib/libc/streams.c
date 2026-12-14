/* SPDX-License-Identifier: ISC */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
struct p9_file {int fd,mode,err,eof,push,allocated;};
static FILE standard[3]={{0,O_RDONLY,0,0,-1,0},{1,O_WRONLY,0,0,-1,0},{2,O_WRONLY,0,0,-1,0}};
FILE *stdin=&standard[0],*stdout=&standard[1],*stderr=&standard[2];
static int flags(const char *s){if(!s||!*s)return -1;int f=*s=='r'?O_RDONLY:*s=='w'?O_WRONLY|O_CREAT|O_TRUNC:*s=='a'?O_WRONLY|O_CREAT|O_APPEND:-1;if(f<0)return f;
    unsigned plus=0,bin=0;for(++s;*s;++s){if(*s=='+'&&!plus){plus=1;f=(f&~O_ACCMODE)|O_RDWR;}else if(*s=='b'&&!bin)bin=1;else return -1;}return f;}
FILE *fdopen(int fd,const char *m){int f=flags(m),actual=fcntl(fd,F_GETFL);if(f<0||actual<0){if(f<0)errno=EINVAL;return 0;}
    if(((f&O_ACCMODE)==O_RDWR&&(actual&O_ACCMODE)!=O_RDWR)||((f&O_ACCMODE)==O_RDONLY&&(actual&O_ACCMODE)==O_WRONLY)||((f&O_ACCMODE)==O_WRONLY&&(actual&O_ACCMODE)==O_RDONLY)||((f&O_APPEND)&&!(actual&O_APPEND))){errno=EINVAL;return 0;}
    FILE *p=malloc(sizeof(*p));if(p)*p=(FILE){fd,f&O_ACCMODE,0,0,-1,1};return p;}
FILE *fopen(const char *name,const char *m){int f=flags(m);if(f<0){errno=EINVAL;return 0;}int fd=open(name,f,0666u);if(fd<0)return 0;FILE *p=fdopen(fd,m);if(!p){int e=errno;close(fd);errno=e;}return p;}
int fileno(FILE *p){if(!p||p->fd<0){errno=EBADF;return -1;}return p->fd;}
int fclose(FILE *p){int fd=fileno(p);if(fd<0)return EOF;int r=close(fd);p->fd=-1;if(p->allocated)free(p);return r;}
int fflush(FILE *p){if(!p)return 0;return fileno(p)<0?EOF:0;}
int ferror(FILE *p){return p->err;}int feof(FILE *p){return p->eof;}void clearerr(FILE *p){p->err=p->eof=0;}
size_t fread(void *out,size_t size,size_t count,FILE *p){if(!size||!count)return 0;if(count>SIZE_MAX/size){errno=EOVERFLOW;p->err=1;return 0;}if(p->mode==O_WRONLY||fileno(p)<0){errno=EBADF;p->err=1;return 0;}
    unsigned char *b=out;size_t total=size*count,i=0;if(p->push>=0){b[i++]=(unsigned char)p->push;p->push=-1;}
    while(i<total){ssize_t k=read(p->fd,b+i,total-i);if(k<0){p->err=1;break;}if(!k){p->eof=1;break;}i+=(size_t)k;}return i/size;}
size_t fwrite(const void *in,size_t size,size_t count,FILE *p){if(!size||!count)return 0;if(count>SIZE_MAX/size){errno=EOVERFLOW;p->err=1;return 0;}if(p->mode==O_RDONLY||fileno(p)<0){errno=EBADF;p->err=1;return 0;}
    if(p->push>=0){if(lseek(p->fd,-1,SEEK_CUR)<0){p->err=1;return 0;}p->push=-1;}
    const unsigned char *b=in;size_t total=size*count,i=0;while(i<total){ssize_t k=write(p->fd,b+i,total-i);if(k<=0){if(!k)errno=EIO;p->err=1;break;}i+=(size_t)k;}return i/size;}
int fgetc(FILE *p){unsigned char c;return fread(&c,1,1,p)==1?c:EOF;}int getc(FILE *p){return fgetc(p);}int ungetc(int c,FILE *p){if(c==EOF||p->push>=0||fileno(p)<0)return EOF;p->push=(unsigned char)c;p->eof=0;return p->push;}
int fputc(int c,FILE *p){unsigned char b=(unsigned char)c;return fwrite(&b,1,1,p)==1?b:EOF;}int putc(int c,FILE *p){return fputc(c,p);}
char *fgets(char *s,int n,FILE *p){if(n<=0){errno=EINVAL;return 0;}int i=0;while(i<n-1){int c=fgetc(p);if(c==EOF){if(!i)return 0;break;}s[i++]=(char)c;if(c=='\n')break;}s[i]=0;return s;}
int fputs(const char *s,FILE *p){size_t n=strlen(s);return fwrite(s,1,n,p)==n?0:EOF;}
int fseeko(FILE *p,off_t o,int whence){if(p->push>=0&&whence==SEEK_CUR){if(o==(-__LONG_MAX__-1)){errno=EOVERFLOW;return -1;}--o;}if(lseek(p->fd,o,whence)<0)return -1;p->push=-1;p->eof=0;return 0;}
off_t ftello(FILE *p){off_t o=lseek(p->fd,0,SEEK_CUR);return o<0?o:o-(p->push>=0);}
int fseek(FILE *p,long o,int w){return fseeko(p,o,w);}long ftell(FILE *p){return ftello(p);}void rewind(FILE *p){(void)fseeko(p,0,SEEK_SET);clearerr(p);}
int vfprintf(FILE *p,const char *fmt,va_list a){va_list b;va_copy(b,a);int n=vsnprintf(0,0,fmt,b);va_end(b);if(n<0)return -1;char *s=malloc((size_t)n+1);if(!s)return -1;int k=vsnprintf(s,(size_t)n+1,fmt,a);if(k!=n||fwrite(s,1,(size_t)n,p)!=(size_t)n)k=-1;free(s);return k;}
int fprintf(FILE *p,const char *fmt,...){va_list a;va_start(a,fmt);int r=vfprintf(p,fmt,a);va_end(a);return r;}
int vsprintf(char *p,const char *f,va_list a){return vsnprintf(p,(size_t)__INT_MAX__+1,f,a);}int sprintf(char *p,const char *f,...){va_list a;va_start(a,f);int r=vsprintf(p,f,a);va_end(a);return r;}
