/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#define main seed_main
#define open mock_open
#define close mock_close
#define read mock_read
#define write mock_write
#define unlink mock_unlink
#define rename mock_rename
#define readlink mock_readlink
#define statx mock_statx
#define fstatx mock_fstatx
#define umask mock_umask
#define printf mock_printf
#define fork mock_fork
#define waitpid mock_waitpid
#define exec mock_exec
#define exit mock_exit
#define getuid mock_getuid
#define setecho mock_setecho
#define gets mock_gets
#include "../usr/bin/randomseed.c"
#undef main
extern void abort(void) __attribute__((noreturn));
extern int puts(const char *);
#define CHECK(x) do{if(!(x)){puts("seed test failed: " #x);abort();}}while(0)
static int scenario,exists,tmp,stage,seeded,mask,syncs,offset;
static int ram,collect,children,opens,uid;
int mock_fork(void){children++;return 42;}
int mock_waitpid(int pid,int *status,int flags)
{
  CHECK(pid==42 && !status && !flags);
  if(collect)seeded=1;
  return pid;
}
int mock_exec(char *p,char **args){(void)p;(void)args;abort();}
int mock_exit(void){abort();}
int mock_getuid(void){return uid;}
int mock_setecho(int n){(void)n;abort();}
char *mock_gets(char *s,int n){(void)s;(void)n;abort();}
void mock_printf(int fd,const char *fmt,...){(void)fd;(void)fmt;}
int mock_statx(const char *p,struct mock_statx *s)
{
  memset(s,0,sizeof *s);
  if(!strcmp(p,"/etc")){s->st.type=T_DIR;s->mode=scenario==6?0777:0755;return 0;}
  if(!strcmp(p,temp) && tmp){s->st.type=T_FILE;s->st.nlink=1;s->mode=0600;return 0;}
  return -1;
}
int mock_readlink(const char *p,char *b,int n){(void)p;(void)b;(void)n;return -1;}
int mock_fstatx(int fd,struct mock_statx *s)
{
  CHECK(fd==3);memset(s,0,sizeof *s);s->st.type=T_FILE;s->st.nlink=scenario==4?2:1;
  s->st.size=scenario==3?31:32;s->mode=scenario==5?0644:0600;return 0;
}
int mock_open(const char *p,int flags)
{
  opens++;offset=0;
  if(!strcmp(p,path)){CHECK(flags== (O_RDONLY|O_NOFOLLOW));return exists?3:-1;}
  CHECK(!strcmp(p,temp));CHECK(flags==(O_WRONLY|O_CREATE|O_EXCL|O_NOFOLLOW) && mask==077 && !tmp);
  tmp=1;stage=4;return 4;
}
int mock_close(int fd){CHECK(fd==3 || fd==4);return 0;}
int mock_read(int fd,void *b,int n)
{
  CHECK(fd==3 && exists);if(offset==32)return 0;
  if(n>7)n=7;
  if(n>32-offset)n=32-offset;
  memset(b,0x41,n);offset+=n;return n;
}
int mock_write(int fd,const void *b,int n)
{
  CHECK(fd==4 && tmp && stage==4 && ((const uchar*)b)[0]==0x42);
  if(n>9)n=9;
  offset+=n;return n;
}
int mock_unlink(const char *p)
{
  if(!strcmp(p,temp)){CHECK(tmp);tmp=0;return 0;}
  CHECK(!strcmp(p,path)&&exists);if(scenario==1)return -1;
  exists=0;stage=1;return 0;
}
int disksync(void)
{
  syncs++;
  if(scenario==2 || (scenario==8 && stage==4) || (scenario==9 && stage==6))return -1;
  if(stage==1)stage=2;else if(stage==4)stage=5;else if(stage==6)stage=7;else abort();
  return 0;
}
int mock_rename(const char *a,const char *b)
{
  CHECK(!strcmp(a,temp)&&!strcmp(b,path)&&stage==5&&tmp&&offset==32);
  if(scenario==7)return -1;
  exists=1;tmp=0;stage=6;return 0;
}
int mock_umask(int n){int old=mask;mask=n;return old;}
int randomctl(int op,void *p,int n)
{
  if(op==RANDOM_STATUS){CHECK(!p && !n);return seeded;}
  if(op==RANDOM_VOLATILE){CHECK(!p && !n);return ram;}
  CHECK(n==32);
  if(op==RANDOM_SEED){CHECK(stage==2 && !exists && ((uchar*)p)[0]==0x41);seeded=1;stage=3;return 0;}
  CHECK(op==RANDOM_GET && seeded);memset(p,0x42,n);return 0;
}
int main(void)
{
  for(scenario=0;scenario<=9;scenario++){
    exists=1;tmp=stage=seeded=mask=syncs=0;
    if(scenario>=1 && scenario<=6){CHECK(load()<0 && !seeded);continue;}
    CHECK(!load() && seeded && !exists && syncs==1);
    if(scenario==0){CHECK(!save() && exists && !tmp && stage==7 && syncs==3 && !mask);}
    else CHECK(save()<0 && seeded);
  }
  puts("persistent seed tests passed: consume ordering permissions short io and synchronization failures");
  char *boot[]={"randomseed","-b",0}, *shutdown[]={"randomseed","-s",0};
  ram=1;scenario=0;exists=1;tmp=stage=seeded=mask=syncs=opens=children=0;
  collect=0;CHECK(seed_main(2,boot)==1 && !seeded && children==1);
  CHECK(exists && !opens && !syncs);
  collect=1;CHECK(!seed_main(2,boot) && seeded && children==2);
  CHECK(exists && !opens && !syncs);
  CHECK(!seed_main(2,boot) && children==2);
  CHECK(!seed_main(2,shutdown) && exists && !opens && !syncs);
  ram=-1;CHECK(seed_main(2,boot)==1 && children==2 && !opens);
  ram=0;seeded=0;stage=syncs=opens=children=0;
  CHECK(!seed_main(2,boot) && seeded && !children && exists && syncs==3);
  puts("RAM rescue fresh entropy startup failure recovery and no seed file access passed");
  return 0;
}
