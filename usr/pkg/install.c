/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "format.h"
#include <bearssl.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#ifdef PKG_HOST_TEST
#define DB "state"
#define PREFIX ""
#else
#define DB "/var/db/pkg"
#define PREFIX "/"
extern int disksync(void);
#endif
#define LOCK DB "/install.lock"
#define INSTALLED DB "/installed"

static unsigned char staged[PKG_COUNT_MAX];
static int record, publishing;

static int
secure(const char *path, int create, int private)
{
  struct stat st;
  if(lstat(path,&st)<0){
    if(!create || errno!=ENOENT || mkdir(path,private?0700:0755)<0 || lstat(path,&st)<0)return -1;
  }
  return S_ISDIR(st.st_mode) && st.st_uid==geteuid() &&
    (private ? (st.st_mode&07777)==0700 : !(st.st_mode&0022)) ? 0 : -1;
}

static int
parents(void)
{
#ifndef PKG_HOST_TEST
  if(geteuid()!=0 || secure("/",0,0)<0 || secure("/var",0,0)<0 || secure("/var/db",0,0)<0)return -1;
#endif
  return secure(DB,0,1);
}

static int
syncdir(const char *path)
{
#ifdef PKG_HOST_TEST
  int fd=open(path,O_RDONLY|O_NOFOLLOW);
  if(fd<0)return -1;
  int r=fsync(fd);
  if(close(fd)<0)r=-1;
  return r;
#else
  (void)path;
  return disksync()<0 ? -1 : 0;
#endif
}

static void
stagepath(char path[128], int i)
{
  snprintf(path,128,LOCK "/file-%d",i);
}

static int
absent(const char *path)
{
  struct stat st;
  return lstat(path,&st)<0 && errno==ENOENT;
}

int
pkgwrite(int fd, const void *buf, size_t len)
{
  const unsigned char *p=buf;
  while(len){
    ssize_t n=write(fd,p,len);
    if(n<0 && errno==EINTR)continue;
    if(n<=0)return -1;
    p+=n;len-=n;
  }
  return 0;
}

int
pkgstageclose(int fd)
{
  int r=0;
#ifdef PKG_HOST_TEST
  if(fsync(fd)<0)r=-1;
#endif
  if(close(fd)<0)r=-1;
  return r;
}

int
pkgstagebegin(const struct package *pkg)
{
  char path[128];
  umask(077);
  if(parents()<0 || secure(INSTALLED,1,1)<0)return -1;
  snprintf(path,sizeof path,INSTALLED "/%s",pkg->name);
  if(!absent(path) || mkdir(LOCK,0700)<0)return -1;
  memset(staged,0,sizeof staged);record=publishing=0;
  if(syncdir(DB)<0)return -1;
  return 0;
}

int
pkgstagerecord(const char *buf, size_t len)
{
  int fd=open(LOCK "/manifest",O_WRONLY|O_CREAT|O_EXCL,0600);
  if(fd<0)return -1;
  record=1;
  int r=pkgwrite(fd,buf,len);
  if(pkgstageclose(fd)<0)r=-1;
  return r;
}

int
pkgstagefile(int i, unsigned long mode)
{
  char path[128];
  stagepath(path,i);
  int fd=open(path,O_WRONLY|O_CREAT|O_EXCL,0600);
  if(fd<0)return -1;
  staged[i]=1;
  if(fchmod(fd,mode)<0){close(fd);return -1;}
  return fd;
}

int
pkgstagefinish(int success)
{
  if(!success && publishing)return -1;
  char path[128];
  for(int i=0;i<PKG_COUNT_MAX;i++)if(staged[i]){
    stagepath(path,i);
    if(unlink(path)<0)return -1;
  }
  if(record && unlink(LOCK "/manifest")<0)return -1;
  if(syncdir(LOCK)<0 || rmdir(LOCK)<0 || syncdir(DB)<0)return -1;
  return 0;
}

static int scan(int, char **, const unsigned char *, int);

int
pkgpublish(const struct package *pkg, char **paths, const unsigned char *dirs, int count)
{
  char path[128], source[128], target[128];
  struct stat st;
  snprintf(target,sizeof target,INSTALLED "/%s",pkg->name);
  if(secure(PREFIX "usr",0,0)<0 || !absent(target) || scan(0,paths,dirs,count)<0)return -1;
  for(int i=0;i<count;i++){
    snprintf(path,sizeof path,PREFIX "%s",paths[i]);
    if(lstat(path,&st)==0){
      if(!dirs[i] || secure(path,0,0)<0)return -1;
    }else if(errno!=ENOENT)return -1;
  }
  if(syncdir(LOCK)<0 || syncdir(DB)<0 || pkgcancelled)return -1;
  /* retain the authenticated manifest and staged files after partial publication */
  publishing=1;
  umask(022);
  for(int i=0;i<count;i++){
    snprintf(path,sizeof path,PREFIX "%s",paths[i]);
    if(dirs[i]){
      if(secure(path,1,0)<0)return -1;
    }else{
      stagepath(source,i);
      if(link(source,path)<0)return -1;
    }
#ifdef PKG_HOST_TEST
    if(syncdir(path)<0)return -1;
    *strrchr(path,'/')=0;
    if(syncdir(path)<0)return -1;
#endif
  }
  if(syncdir(LOCK)<0 || link(LOCK "/manifest",target)<0 || syncdir(INSTALLED)<0)return -1;
  return 0;
}

static int
conflict(const char *path, int dir, char **paths, const unsigned char *dirs, int count)
{
  int lo=0,hi=count;
  while(lo<hi){
    int mid=lo+(hi-lo)/2,cmp=strcmp(path,paths[mid]);
    if(!cmp)return !dir || !dirs[mid];
    if(cmp<0)hi=mid;else lo=mid+1;
  }
  return 0;
}

static int
checkparents(const char *path)
{
  char parent[128];
  snprintf(parent,sizeof parent,PREFIX "%s",path);
  for(char *p=parent+strlen(PREFIX);*p;p++)if(*p=='/'){
    *p=0;
    if(secure(parent,0,0)<0)return -1;
    *p='/';
  }
  return 0;
}

static int
checkfile(const char *path, const char *mode, unsigned long bytes, const char *hex)
{
  char target[128];
  struct stat st;
  unsigned char buf[4096], digest[32];
  static const char digits[]="0123456789abcdef";
  if(checkparents(path)<0)return -1;
  snprintf(target,sizeof target,PREFIX "%s",path);
  int fd=pkgopen(target,bytes),r=-1;
  if(fd<0)return -1;
  if(fstat(fd,&st)<0 || st.st_uid!=geteuid() || st.st_nlink!=1 ||
     (unsigned long)st.st_size!=bytes || (st.st_mode&07777)!=(strcmp(mode,"0755")?0644:0755))goto done;
  br_sha256_context hash;
  br_sha256_init(&hash);
  while(bytes){
    size_t n=bytes>sizeof buf?sizeof buf:bytes;
    if(pkgread(fd,buf,n)<0)goto done;
    br_sha256_update(&hash,buf,n);bytes-=n;
  }
  ssize_t n;
  do {n=read(fd,buf,1);}while(n<0 && errno==EINTR);
  if(n!=0)goto done;
  br_sha256_out(&hash,digest);
  for(int i=0;i<32;i++)if(hex[2*i]!=digits[digest[i]>>4] || hex[2*i+1]!=digits[digest[i]&15])goto done;
  r=0;
done:
  if(close(fd)<0)r=-1;
  return r;
}

static int
readrecord(const char *name, int output, char **paths, const unsigned char *dirs, int count, unsigned long *budget)
{
  char path[128],*buf=NULL,*v[6],*line,*p,*version,*previous=NULL;
  struct stat st;
  unsigned long bytes, total=0;
  if(!pkgname(name))return -1;
  snprintf(path,sizeof path,INSTALLED "/%s",name);
  int fd=pkgopen(path,PKG_TEXT_MAX),r=-1,entries=0,files=0;
  if(fd<0)return -1;
  if(fstat(fd,&st)<0 || st.st_uid!=geteuid() || (st.st_mode&07777)!=0600 || st.st_nlink!=1 ||
     st.st_size<=0 || (unsigned long)st.st_size>PKG_TEXT_MAX || (unsigned long)st.st_size>*budget)goto done;
  *budget-=st.st_size;
  buf=malloc((size_t)st.st_size+1);
  if(!buf || pkgread(fd,buf,st.st_size)<0 || memchr(buf,0,st.st_size))goto done;
  buf[st.st_size]=0;p=buf;
  line=pkgline(&p);
  if(!line || strcmp(line,"P9META1") || pkgfields(pkgline(&p),v,6)<0 || strcmp(v[0],"pkg") ||
     strcmp(v[1],name) || !pkgversion(v[2]) || strcmp(v[3],"i386") || strcmp(v[4],"p9-i386-1") || strcmp(v[5],"-"))goto done;
  version=v[2];
  while(*p){
    line=pkgline(&p);
    if(!line || ++entries>PKG_COUNT_MAX)goto done;
    int dir=*line=='d';
    if(pkgfields(line,v,dir?3:5)<0 || strcmp(v[0],dir?"d":"f") ||
       (strcmp(v[1],"0755") && (dir || strcmp(v[1],"0644"))))goto done;
    char *file=v[dir?2:4];
    if(!pkgpath(file) || (!previous && (!dir || strcmp(file,"usr/local"))) ||
       (previous && strcmp(previous,file)>=0) ||
       (!dir && (pkgdecimal(v[2],PKG_EXPANDED_MAX,&bytes)<0 || !pkgdigest(v[3]))) ||
       conflict(file,dir,paths,dirs,count))goto done;
    if(!dir){
      if(bytes>PKG_EXPANDED_MAX-total)goto done;
      files++;total+=bytes;
    }
    if(output==3 || output==4){
      char target[128];
      snprintf(target,sizeof target,PREFIX "%s",file);
      if(dir){
        if(checkparents(file)<0 || secure(target,0,0)<0)goto done;
      }else{
        if(checkfile(file,v[1],bytes,v[3])<0){
          fprintf(stderr,"pkgplan: missing, modified or unsafe file: %s\n",file);goto done;
        }
        if(output==4){
          if(unlink(target)<0)goto done;
          *strrchr(target,'/')=0;
          if(syncdir(target)<0)goto done;
        }
      }
    }
    previous=file;
  }
  if(!entries)goto done;
  if(output==1)printf("%s-%s\n",name,version);
  if(output==3)printf("%s-%s: %d files verified\n",name,version,files);
  if(output==4)printf("%s-%s: %d files removed\n",name,version,files);
  if(output==5)printf("name: %s\nversion: %s\narchitecture: i386\nabi: p9-i386-1\ndependencies: none\nfiles: %d\npayload: %lu bytes\n",name,version,files,total);
  if(output==2){
    if(lseek(fd,0,SEEK_SET)!=0 || pkgread(fd,buf,st.st_size)<0 ||
       fwrite(buf,1,st.st_size,stdout)!=(size_t)st.st_size)goto done;
  }
  r=0;
done:
  free(buf);
  if(close(fd)<0)r=-1;
  return r;
}

static int
scan(int output, char **paths, const unsigned char *dirs, int count)
{
  DIR *dir=opendir(INSTALLED);
  if(!dir)return -1;
  int r=0,entries=0;
  unsigned long budget=(count?31U:32U)*1024*1024;
  struct dirent *entry;
  errno=0;
  while((entry=readdir(dir))){
    if(!strcmp(entry->d_name,".") || !strcmp(entry->d_name,".."))continue;
    if(++entries>PKG_COUNT_MAX-(count?1:0) || readrecord(entry->d_name,output,paths,dirs,count,&budget)<0){r=-1;break;}
    errno=0;
  }
  if(errno)r=-1;
  if(closedir(dir)<0)r=-1;
  return r;
}

int
pkginfo(const char *name, int raw)
{
#ifndef PKG_HOST_TEST
  if(geteuid()!=0)return -1;
#endif
  if(absent(DB))return name?-1:0;
  if(parents()<0)return -1;
  if(!absent(LOCK) || !absent(DB "/lock")){
    fprintf(stderr,"pkg_info: transaction active or interrupted; metadata does not verify payload integrity\n");
    if(!name)return -1;
  }
  if(absent(INSTALLED))return name?-1:0;
  if(secure(INSTALLED,0,1)<0)return -1;
  unsigned long budget=PKG_TEXT_MAX;
  if(name)return readrecord(name,raw?2:5,NULL,NULL,0,&budget);
  return scan(1,NULL,NULL,0);
}

int
pkgoperate(const char *name, int remove)
{
  unsigned long budget=PKG_TEXT_MAX;
  int r=-1, pending=0;
#ifndef PKG_HOST_TEST
  if(geteuid()!=0)return -1;
#endif
  if((remove && !name) || (name && !pkgname(name)))return -1;
  if(absent(DB))return name?-1:0;
  if(parents()<0)return -1;
  if(mkdir(DB "/lock",0700)<0){fprintf(stderr,"pkgplan: repository transaction active or interrupted\n");return -1;}
  if(syncdir(DB)<0)goto done;
  if(!absent(LOCK)){fprintf(stderr,"pkgplan: installation or removal transaction retained; inspect before retrying\n");goto done;}
  if(absent(INSTALLED)){r=name?-1:0;goto done;}
  if(secure(INSTALLED,0,1)<0)goto done;
  if(!name){r=scan(3,NULL,NULL,0);goto done;}
  if(readrecord(name,3,NULL,NULL,0,&budget)<0)goto done;
  if(!remove){r=0;goto done;}
  if(pkgcancelled)goto done;
  if(scan(0,NULL,NULL,0)<0 || mkdir(LOCK,0700)<0)goto done;
  pending=1;
  char path[128];
  snprintf(path,sizeof path,INSTALLED "/%s",name);
  /* keep a copy of the manifest until all removals are durable */
  int src=pkgopen(path,PKG_TEXT_MAX), dst=-1;
  if(src<0)goto done;
  dst=open(LOCK "/remove",O_WRONLY|O_CREAT|O_EXCL,0600);
  if(dst<0){close(src);goto done;}
  unsigned char buf[4096];
  ssize_t n;
  int copied=0;
  unsigned long remaining=PKG_TEXT_MAX;
  while((n=read(src,buf,sizeof buf))!=0){
    if(n<0 && errno==EINTR)continue;
    if(n<0 || (unsigned long)n>remaining || pkgwrite(dst,buf,n)<0){copied=-1;break;}
    remaining-=n;
  }
  if(close(src)<0)copied=-1;
  if(pkgstageclose(dst)<0)copied=-1;
  if(copied<0 || syncdir(LOCK)<0 || syncdir(DB)<0)goto done;
  budget=PKG_TEXT_MAX;
  if(readrecord(name,4,NULL,NULL,0,&budget)<0 || unlink(path)<0 || syncdir(INSTALLED)<0 ||
     unlink(LOCK "/remove")<0 || syncdir(LOCK)<0 || rmdir(LOCK)<0 || syncdir(DB)<0)goto done;
  pending=0;r=0;
done:
  if(pending)fprintf(stderr,"pkgplan: interrupted removal retained at %s\n",LOCK);
  if(pkgstatefinish()<0)r=-1;
  return r;
}
