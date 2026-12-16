/* SPDX-License-Identifier: ISC */
#include "extract.h"
#include "vendor/zlib/zlib.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <errno.h>
#define SET_LIMIT (256ull*1024*1024)
struct stream {z_stream z;int fd,eof;uint64_t total,limit;uint8_t input[32768];};
struct dir_mode {char path[256];unsigned mode;struct dir_mode *next;};
static voidpf zalloc_mem(voidpf opaque,uInt n,uInt size){(void)opaque;return calloc(n,size);}
static void zfree_mem(voidpf opaque,voidpf p){(void)opaque;free(p);}
static int output(struct stream *s,void *buf,unsigned n){
    if(s->eof)return 0;
    s->z.next_out=buf;s->z.avail_out=n;
    while(s->z.avail_out){
        if(!s->z.avail_in){ssize_t r=read(s->fd,s->input,sizeof(s->input));if(r<=0)return -1;s->z.next_in=s->input;s->z.avail_in=(unsigned)r;}
        unsigned before=s->z.avail_out,in=s->z.avail_in;int r=inflate(&s->z,Z_NO_FLUSH);
        s->total+=before-s->z.avail_out;if(s->total>s->limit)return -1;
        if(r==Z_STREAM_END){s->eof=1;break;}
        if(r!=Z_OK||(before==s->z.avail_out&&in==s->z.avail_in))return -1;
    }
    return (int)(n-s->z.avail_out);
}
static int exact(struct stream *s,void *p,unsigned n){return output(s,p,n)==(int)n;}
static int zeroes(const uint8_t *p,unsigned n){for(unsigned i=0;i<n;++i)if(p[i])return 0;return 1;}
static int number(const uint8_t *p,unsigned n,uint64_t *out){uint64_t v=0;unsigned i=0;while(i<n&&p[i]==' ')++i;unsigned digits=0;
    while(i<n&&p[i]>='0'&&p[i]<='7'){if(v>(UINT64_MAX-(p[i]-'0'))/8)return 0;v=v*8+p[i++]-'0';++digits;}
    while(i<n){if(p[i]&&p[i]!=' ')return 0;++i;}if(!digits)return 0;*out=v;return 1;}
static unsigned field(const uint8_t *p,unsigned n){unsigned i=0;while(i<n&&p[i])++i;return i;}
static int member_name(const uint8_t *h,char *name){
    unsigned a=field(h+345,155),b=field(h,100),n=0;
    if(!b||a+b+(a!=0)>250)return 0;
    if(a){memcpy(name,h+345,a);n=a;name[n++]='/';}memcpy(name+n,h,b);n+=b;
    if(h[156]=='5'&&n&&name[n-1]=='/')--n;
    name[n]=0;if(!n||name[0]=='/')return 0;
    for(unsigned i=0;i<n;){unsigned start=i;while(i<n&&name[i]!='/'){if((unsigned char)name[i]<32)return 0;++i;}unsigned len=i-start;
        if(!len||(len==1&&name[start]=='.')||(len==2&&name[start]=='.'&&name[start+1]=='.'))return 0;
        if(i<n&&++i==n)return 0;}
    return 1;
}
static int ensure_dir(const char *p){struct stat st;if(!lstat(p,&st))return S_ISDIR(st.st_mode);return errno==ENOENT&&!mkdir(p,0755);}
static int destination(const char *root,const char *name,char *path){size_t r=strlen(root),n=strlen(name);if(!r||r+n+2>256)return 0;
    memcpy(path,root,r);if(path[r-1]!='/')path[r++]='/';memcpy(path+r,name,n+1);
    for(size_t i=r;i<r+n;++i)if(path[i]=='/'){path[i]=0;int ok=ensure_dir(path);path[i]='/';if(!ok)return 0;}
    return 1;
}
static int write_all(int fd,const void *p,size_t n){const uint8_t *b=p;while(n){ssize_t w=write(fd,b,n);if(w<=0||(size_t)w>n)return 0;b+=w;n-=w;}return 1;}
static int regular(struct stream *s,const char *path,uint64_t size,unsigned mode,int install){
    unsigned initial=install&&(mode&0200)?mode:0600;
    int fd=open(path,O_WRONLY|O_CREAT|O_EXCL,initial);if(fd<0)return 0;static uint8_t buf[32768];int ok=1;
    while(size){unsigned n=size>sizeof(buf)?sizeof(buf):(unsigned)size;if(!exact(s,buf,n)||!write_all(fd,buf,n)){ok=0;break;}size-=n;}
    if(install){
        struct stat st;
        if(ok&&(fstat(fd,&st)<0||((st.st_mode&0777)!=mode&&fchmod(fd,mode)<0)))ok=0;
        // native ffs transactions already flush and unmount flushes the volume
    }else if(ok&&fsync(fd)<0)ok=0;
    if(close(fd)<0)ok=0;
    if(!install&&ok&&chmod(path,mode)<0)ok=0;
    if(!ok)unlink(path);
    return ok;
}
/* reject symlinks that could leave the destination tree */
static int link_safe(const char *name,const char *target){
    if(!*target||*target=='/')return 0;
    unsigned depth=0;for(const char *p=name;*p;++p)if(*p=='/')++depth;
    for(const char *p=target;*p;){const char *a=p;unsigned n=0;while(*p&&*p!='/'){++p;++n;}if(n==2&&a[0]=='.'&&a[1]=='.'){if(!depth)return 0;--depth;}else if(n&&!(n==1&&a[0]=='.'))++depth;if(*p)++p;}
    return 1;
}
static int extract(const char *archive,const char *root,int install){
    struct stat st;if(lstat(root,&st)<0||!S_ISDIR(st.st_mode))return 0;
    struct stream *s=calloc(1,sizeof(*s));if(!s)return 0;
    s->limit=SET_LIMIT;s->fd=open(archive,O_RDONLY);if(s->fd<0){free(s);return 0;}
    s->z.zalloc=zalloc_mem;s->z.zfree=zfree_mem;int ok=0,init=inflateInit2(&s->z,31)==Z_OK;
    uint8_t h[512];struct dir_mode *dirs=0;unsigned entries=0;
    if(!init)goto out;
    while(exact(s,h,sizeof(h))){
        if(zeroes(h,sizeof(h))){if(!exact(s,h,sizeof(h))||!zeroes(h,sizeof(h)))break;
            int n;while((n=output(s,h,sizeof(h)))>0)if(!zeroes(h,(unsigned)n))goto out;
            if(n<0||!s->eof||s->z.avail_in||read(s->fd,h,1)!=0)break;
            ok=1;break;}
        if(++entries>65536)break;
        if(entries%64==0){printf("  %u archive entries processed\n",entries-1);fflush(stdout);}
        uint64_t checksum,size,mode;unsigned sum=0;for(unsigned i=0;i<512;++i)sum+=(i>=148&&i<156)?32:h[i];
        if(memcmp(h+257,"ustar",5)||!number(h+148,8,&checksum)||sum!=checksum||!number(h+124,12,&size)||size>SET_LIMIT||!number(h+100,8,&mode)||mode>01777)break;
        char name[256],path[256];if(!member_name(h,name)||!destination(root,name,path))break;
        unsigned type=h[156];if(type=='5'){
            if(size||!ensure_dir(path))break;
            struct dir_mode *d=malloc(sizeof(*d));if(!d)break;strcpy(d->path,path);d->mode=(unsigned)mode;d->next=dirs;dirs=d;
        }else if(type=='2'){
            char link[101];unsigned n=field(h+157,100);memcpy(link,h+157,n);link[n]=0;
            if(size||!link_safe(name,link)||symlink(link,path)<0)break;
        }else if(type=='0'||!type){if(mode>0777||!regular(s,path,size,(unsigned)mode,install))break;}
        else break;
        unsigned pad=(unsigned)((512-size%512)%512);if(pad&&!exact(s,h,pad))break;
    }
 out:
    while(dirs){struct dir_mode *d=dirs;dirs=d->next;if(ok){struct stat st;if(!install||lstat(d->path,&st)<0||(st.st_mode&07777)!=d->mode){if(chmod(d->path,d->mode)<0)ok=0;}}free(d);}
    if(init)inflateEnd(&s->z);
    close(s->fd);free(s);return ok;
}

int extract_set(const char *archive,const char *root){return extract(archive,root,0);}
int extract_install_set(const char *archive,const char *root){return extract(archive,root,1);}

int stream_image(const char *path,uint64_t size,int (*consume)(void *,uint64_t,const uint8_t *,size_t),void *arg){
    if(!size || size>UINT64_C(1073741824) || size%65536 || !consume)return 0;
    struct stream *s=calloc(1,sizeof(*s));uint8_t *buf=malloc(65536);int ok=0;
    if(!s||!buf){free(s);free(buf);return 0;}
    s->limit=size;s->fd=open(path,O_RDONLY);if(s->fd<0)goto out;
    s->z.zalloc=zalloc_mem;s->z.zfree=zfree_mem;
    if(inflateInit2(&s->z,31)!=Z_OK)goto close_file;
    for(uint64_t off=0;off<size;off+=65536){
        if(!exact(s,buf,65536)||!consume(arg,off,buf,65536))goto finish;
    }
    if(output(s,buf,1)==0 && s->eof && !s->z.avail_in && read(s->fd,buf,1)==0)ok=1;
 finish:
    inflateEnd(&s->z);
 close_file:
    if(close(s->fd)<0)ok=0;
 out:
    free(s);free(buf);return ok;
}
