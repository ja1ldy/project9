/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "format.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#ifdef PKG_HOST_TEST
#define STATE_DIR "state"
#else
#define STATE_DIR "/var/db/pkg"
extern int disksync(void);
#endif

static int
secure_dir(const char *path, int create, int private)
{
  struct stat st;
  if(lstat(path,&st)<0){
    if(!create || errno!=ENOENT || mkdir(path,private?0700:0755)<0 || lstat(path,&st)<0)return -1;
  }
  if(!S_ISDIR(st.st_mode) || st.st_uid!=geteuid() ||
     (private ? (st.st_mode&07777)!=0700 : (st.st_mode&0022)!=0))return -1;
  return 0;
}

static int
sync_state(void)
{
#ifdef PKG_HOST_TEST
  int fd=open(STATE_DIR,O_RDONLY|O_NOFOLLOW);
  if(fd<0)return -1;
  int r=fsync(fd);
  if(close(fd)<0)r=-1;
  return r;
#else
  return disksync()<0 ? -1 : 0;
#endif
}

static int
read_state(const char *path, unsigned long *generation, char digest[65], char key[65])
{
  struct stat st;
  char buf[160], *v[4], *p=buf;
  if(lstat(path,&st)<0)return errno==ENOENT ? 0 : -1;
  if(!S_ISREG(st.st_mode))return -1;
  int fd=open(path,O_RDONLY|O_NOFOLLOW|O_NONBLOCK);
  if(fd<0)return -1;
  int r=-1;
  if(fstat(fd,&st)<0 || !S_ISREG(st.st_mode) || st.st_uid!=geteuid() ||
     (st.st_mode&07777)!=0600 || st.st_nlink!=1 || st.st_size<=0 ||
     (unsigned long)st.st_size>=sizeof buf || pkgread(fd,buf,st.st_size)<0 ||
     memchr(buf,0,st.st_size))goto done;
  buf[st.st_size]=0;
  unsigned char extra;
  ssize_t n;
  do {n=read(fd,&extra,1);}while(n<0 && errno==EINTR);
  if(n!=0 || pkgfields(pkgline(&p),v,4)<0 || *p || strcmp(v[0],"P9STATE1") ||
     pkgdecimal(v[1],2147483647UL,generation)<0 || !*generation ||
     !pkgdigest(v[2]) || !pkgdigest(v[3]))goto done;
  strcpy(digest,v[2]);strcpy(key,v[3]);r=1;
done:
  if(close(fd)<0)r=-1;
  return r;
}

static int
publish(const char *path, const char *temp, const struct repository *repo)
{
  char buf[160];
  int len=snprintf(buf,sizeof buf,"P9STATE1\t%lu\t%s\t%s\n",repo->generation,repo->indexdigest,repo->keydigest);
  if(len<=0 || (size_t)len>=sizeof buf)return -1;
  int fd=open(temp,O_WRONLY|O_CREAT|O_EXCL,0600);
  if(fd<0)return -1;
  int r=0, off=0;
  while(off<len){
    ssize_t n=write(fd,buf+off,len-off);
    if(n<0 && errno==EINTR)continue;
    if(n<=0){r=-1;break;}
    off+=n;
  }
#ifdef PKG_HOST_TEST
  if(r==0 && fsync(fd)<0)r=-1;
#endif
  if(close(fd)<0)r=-1;
  if(r==0 && sync_state()==0 && rename(temp,path)==0)return sync_state();
  if(unlink(temp)<0)return -1;
  return -1;
}

int
pkgstate(const char *channel, const struct repository *repo, int hold)
{
  char path[64],temp[64],digest[65],key[65];
  unsigned long generation=0;
  const char *lock=STATE_DIR "/lock";
  umask(077);
#ifndef PKG_HOST_TEST
  if(geteuid()!=0 || secure_dir("/",0,0)<0 || secure_dir("/var",0,0)<0 ||
     secure_dir("/var/db",1,0)<0)return -1;
#endif
  if(strcmp(channel,"current") && strcmp(channel,"stable"))return -1;
  if(secure_dir(STATE_DIR,1,1)<0)return -1;
  if(mkdir(lock,0700)<0){fprintf(stderr,"pkgplan: repository transaction active or interrupted\n");return -1;}
  snprintf(path,sizeof path,"%s/%s",STATE_DIR,channel);
  snprintf(temp,sizeof temp,"%s/%s.new",STATE_DIR,channel);
  int r=-1;
  struct stat st;
  if(sync_state()<0)goto done;
  /* an interrupted publication must be inspected before reuse */
  if(lstat(temp,&st)==0 || errno!=ENOENT ||
     lstat(STATE_DIR "/install.lock",&st)==0 || errno!=ENOENT){
    fprintf(stderr,"pkgplan: retained transaction or temporary state; inspect before retrying\n");goto done;
  }
  int found=read_state(path,&generation,digest,key);
  if(found<0 || (found && (strcmp(key,repo->keydigest) || generation>repo->generation ||
     (generation==repo->generation && strcmp(digest,repo->indexdigest)))))goto done;
  if(found && generation==repo->generation)r=sync_state();
  else r=publish(path,temp,repo);
done:
  if(r==0 && hold)return 0;
  if(pkgstatefinish()<0)r=-1;
  return r;
}

int
pkgstatefinish(void)
{
  int r=rmdir(STATE_DIR "/lock");
  if(sync_state()<0)r=-1;
  return r;
}
