/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "doas_policy.h"
#include "doas_command.h"
static int probe(const char *path){return !strcmp(path,"/bin/halt") || !strcmp(path,"/usr/bin/example") || !strcmp(path,"/bin/reboot");}
static int group(void *context, unsigned int gid){return gid == *(unsigned int *)context;}
static int check(const char *rule, const char *user, const char *path, char **args){
  char text[4096]; unsigned int gid=7350;
  assert(strlen(rule)<sizeof(text)); strcpy(text,rule);
  return doas_policy(text,user,path,args,group,&gid);
}
int main(void){
  char *empty[]={"/bin/id",0}, *arg[]={"/bin/id","-u",0};
  assert(check("# default\n","alice","/bin/id",empty)==0);
  assert(check("permit alice cmd /bin/id args\n","alice","/bin/id",empty)==1);
  assert(check("permit alice cmd /bin/id args\n","alice","/bin/id",arg)==0);
  assert(check("permit alice cmd /bin/id args -u\n","alice","/bin/id",arg)==1);
  assert(check("permit alice cmd /bin/id\n","bob","/bin/id",empty)==0);
  assert(check("permit :7350 as root cmd /bin/id\n","bob","/bin/id",empty)==1);
  assert(check("permit :7351 cmd /bin/id\n","bob","/bin/id",empty)==0);
  assert(check("permit alice cmd /bin/id\ndeny alice cmd /bin/id\n","alice","/bin/id",empty)==0);
  assert(check("permit alice cmd /bin/id\npermit nopass alice\n","alice","/bin/id",empty)==-1);
  assert(check("permit :65536 cmd /bin/id\n","alice","/bin/id",empty)==-1);
  assert(check("permit alice as bob cmd /bin/id\n","alice","/bin/id",empty)==-1);
  assert(check("permit alice cmd /bin/../bin/id\n","alice","/bin/id",empty)==-1);
  assert(!doas_path("/bin//id") && !doas_path("/bin/id/") && !doas_path("bin/id"));
  assert(check("permit alice cmd /bin/id args -u # comment\n","alice","/bin/id",arg)==1);
  assert(check("permit alice as root\n","alice","/bin/reboot",empty)==1);
  assert(check("permit alice\n","bob","/bin/reboot",empty)==0);
  assert(check("permit :7350\n","bob","/bin/reboot",empty)==1);
  assert(check("permit alice\ndeny alice cmd /bin/reboot\n","alice","/bin/reboot",empty)==0);
  assert(check("permit alice\ndeny alice\n","alice","/bin/id",arg)==0);
  assert(check("permit alice as\n","alice","/bin/id",empty)==-1);
  assert(check("permit alice args\n","alice","/bin/id",empty)==-1);
  assert(check("permit alice cmd /bin/poweroff args\n","alice","/bin/halt",empty)==1);
  assert(check("permit alice\ndeny alice cmd /bin/poweroff\n","alice","/bin/halt",empty)==0);
  char resolved[512];
  assert(doas_resolve("poweroff",resolved,sizeof(resolved),probe)==0 && !strcmp(resolved,"/bin/halt"));
  assert(doas_resolve("/bin/poweroff",resolved,sizeof(resolved),probe)==0 && !strcmp(resolved,"/bin/halt"));
  assert(doas_resolve("reboot",resolved,sizeof(resolved),probe)==0 && !strcmp(resolved,"/bin/reboot"));
  assert(doas_resolve("example",resolved,sizeof(resolved),probe)==0 && !strcmp(resolved,"/usr/bin/example"));
  assert(doas_resolve("./reboot",resolved,sizeof(resolved),probe)<0);
  assert(doas_resolve("missing",resolved,sizeof(resolved),probe)<0);
  assert(doas_resolve("reboot",resolved,5,probe)<0);
  puts("doas policy and command resolution tests passed");
}
