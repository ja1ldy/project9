/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "types.h"
#include "user.h"
#include "stat.h"
#include "fcntl.h"
#include "random.h"
#include "p9abi.h"

int disksync(void);
int readlink(const char *,char *,int);
static const char path[]="/etc/random.seed", temp[]="/etc/random.seed.new";
static void wipe(void *p,uint n){volatile uchar *q=p;while(n--) *q++=0;}
static int trusted_dir(void)
{
  struct statx s; char c;
  return readlink("/etc",&c,1)<0 && statx("/etc",&s)==0 &&
         s.st.type==T_DIR && !s.uid && !(s.mode&022);
}
static int exact(int fd,uchar *p,int n,int writing)
{
  while(n){int r=writing?write(fd,p,n):read(fd,p,n);if(r<=0 || r>n)return -1;p+=r;n-=r;}
  return 0;
}
static int save(void)
{
  uchar b[32]; int fd,r=-1,old;
  if(!trusted_dir() || randomctl(RANDOM_GET,b,32)<0)return -1;
  // discard only an interrupted private temporary file
  struct statx s;
  if(statx(temp,&s)==0){
    char c;
    if(readlink(temp,&c,1)>=0 || s.st.type!=T_FILE || s.uid || s.st.nlink!=1 || (s.mode&077) || unlink(temp)<0)goto done;
  }
  old=umask(077);
  fd=open(temp,O_WRONLY|O_CREATE|O_EXCL|O_NOFOLLOW);
  umask(old);
  if(fd<0)goto done;
  int ok=exact(fd,b,32,1)==0;
  if(close(fd)<0)ok=0;
  if(!ok || disksync()<0 || rename(temp,path)<0 || disksync()<0)goto done;
  r=0;
done:
  wipe(b,sizeof b);return r;
}
static int load(void)
{
  struct statx s; uchar b[32],extra; int fd,r=-1;
  if(!trusted_dir())return -1;
  fd=open(path,O_RDONLY|O_NOFOLLOW);
  if(fd<0)return -1;
  int ok=fstatx(fd,&s)==0 && s.st.type==T_FILE && !s.uid && s.st.nlink==1 &&
         !(s.mode&077) && s.st.size==32 && exact(fd,b,32,0)==0 && read(fd,&extra,1)==0;
  if(close(fd)<0)ok=0;
  // consume the old seed durably before exposing random output
  if(ok && unlink(path)==0 && disksync()==0 && randomctl(RANDOM_SEED,b,32)==0)r=0;
  wipe(b,sizeof b);return r;
}
static int hex(int c)
{
  if(c>='0' && c<='9')return c-'0';
  if(c>='a' && c<='f')return c-'a'+10;
  if(c>='A' && c<='F')return c-'A'+10;
  return -1;
}
static int inputseed(void)
{
  char line[68]; uchar b[32]; int r=-1;
  if(setecho(0)<0){printf(2,"randomseed: use the physical or serial console\n");return -1;}
  printf(1,"Enter 64 hexadecimal characters from a trusted random source (hidden): ");
  gets(line,sizeof line);setecho(1);printf(1,"\n");
  if(strlen(line)!=65 || (line[64]!='\n' && line[64]!='\r'))goto done;
  for(int i=0;i<32;i++){
    int a=hex(line[2*i]),c=hex(line[2*i+1]);if(a<0 || c<0)goto done;b[i]=(a<<4)|c;
  }
  r=randomctl(RANDOM_FRESH_SEED,b,32);
done:
  wipe(line,sizeof line);wipe(b,sizeof b);return r;
}
int main(int argc,char **argv)
{
  int ready=randomctl(RANDOM_STATUS,0,0);
  if(argc==1){printf(1,"random: %s\n",ready==1?"seeded":"not seeded");return ready==1?0:1;}
  if(argc==2 && !strcmp(argv[1],"-t")){
    uchar a[32],b[32]; int different=0;
    if(randomctl(RANDOM_GET,a,32)<0 || randomctl(RANDOM_GET,b,32)<0){
      wipe(a,sizeof a);wipe(b,sizeof b);printf(2,"random: unavailable\n");return 1;
    }
    for(int i=0;i<32;i++)different|=a[i]^b[i];
    wipe(a,sizeof a);wipe(b,sizeof b);
    printf(1,"random: %s\n",different?"consecutive reads differ":"unexpected repeated output");return !different;
  }
  if(argc!=2 || getuid()!=0){printf(2,"usage: randomseed [-b|-s|-i|-H|-t] (root for changes)\n");return 2;}
  int ram=randomctl(RANDOM_VOLATILE,0,0);
  if(ram!=0 && ram!=1){printf(2,"randomseed: cannot determine root storage\n");return 1;}
  if(!strcmp(argv[1],"-b")){
    if(ready!=1 && (ram || load()<0)){
      int pid=fork();
      if(pid==0){
        char *args[]={"jitterseed",0};
        exec("/bin/jitterseed",args);
        exit();
      }
      if(pid>0)waitpid(pid,0,0);
      if(randomctl(RANDOM_STATUS,0,0)!=1){
        printf(1,"random: automatic seed unavailable; run randomseed -i\n");return 1;
      }
    }
  }else if(!strcmp(argv[1],"-s")){
    if(ready!=1)return 0;
  }else if(!strcmp(argv[1],"-i")){
    if(inputseed()<0){printf(2,"randomseed: seed input failed\n");return 1;}
  }else if(!strcmp(argv[1],"-H")){
    if(randomctl(RANDOM_HARDWARE,0,0)<0){printf(2,"randomseed: rdrand unavailable or failed\n");return 1;}
  }else {printf(2,"usage: randomseed [-b|-s|-i|-H|-t]\n");return 2;}
  if(ram){
    if(strcmp(argv[1],"-s"))printf(1,"random: seeded for this RAM rescue boot\n");
    return 0;
  }
  if(save()<0){printf(2,"randomseed: seeded but cannot persist next seed\n");return 1;}
  if(strcmp(argv[1],"-s"))printf(1,"random: seeded and next boot seed saved\n");
  return 0;
}
