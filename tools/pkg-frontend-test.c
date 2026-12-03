/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define main frontend_main
#include "../usr/pkg/frontend.c"
#undef main

static const char *badpath;
static int badmode, calls;
static uid_t uid;

uid_t
__wrap_geteuid(void)
{
  return uid;
}

int
__wrap_lstat(const char *path, struct stat *st)
{
  memset(st,0,sizeof(*st));
  st->st_dev=1;
  st->st_mode=(!strcmp(path,SCRIPT) || !strcmp(path,"/bin/pksh"))?S_IFREG|0644:S_IFDIR|0755;
  if(badpath && !strcmp(path,badpath)){
    if(badmode==1)st->st_uid=1000;
    if(badmode==2)st->st_mode|=0022;
    if(badmode==3)st->st_mode=S_IFLNK|0777;
    if(badmode==4)st->st_dev=2;
    if(badmode==5)return -1;
  }
  return 0;
}

int
__wrap_execve(const char *path, char *const args[], char *const env[])
{
  assert(!strcmp(path,"/bin/pksh") && !strcmp(args[0],path));
  assert(!strcmp(args[1],SCRIPT) && !strcmp(args[2],"-n") && !strcmp(args[3],"hello") && !args[4]);
  assert(!strcmp(env[0],"PATH=/bin:/usr/bin") && !strcmp(env[1],"HOME=/root") && !env[5]);
  calls++;
  return -1;
}

int
main(void)
{
  char *args[]={PKG_COMMAND,"-n","hello",NULL};
  uid=1000;
  assert(frontend_main(3,args)==1 && !calls);
  uid=0;
  assert(frontend_main(32,args)==2 && !calls);
  const char *paths[]={"/","/usr","/usr/libexec","/usr/libexec/pkg",SCRIPT,"/bin","/bin/pksh"};
  for(unsigned i=0;i<sizeof(paths)/sizeof(paths[0]);i++){
    badpath=paths[i];
    for(badmode=1;badmode<=5;badmode++){
      if(i==0 && badmode==4)continue;
      assert(frontend_main(3,args)==1 && !calls);
    }
  }
  badpath=NULL;
  assert(frontend_main(3,args)==1 && calls==1);
  puts("fixed package frontend path, arguments and trust rejection passed");
  return 0;
}
