/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "types.h"
#include "user.h"
#include "stat.h"
#include "account.h"

#define main doas_main
#include "../usr/bin/doas.c"
#undef main

static int uid = 1000, prompts, calls, fail;
static const char *expected, *argument;

int getuid(void) { return uid; }
int statx(const char *path, struct statx *st)
{
  memset(st, 0, sizeof(*st));
  st->st.type = T_FILE;
  st->mode = 0755;
  if(!strcmp(path,"/bin/halt") || !strcmp(path,"/bin/reboot") || !strcmp(path,"/bin/id") || !strcmp(path,"/bin/pkg_add")) return 0;
  if(!strcmp(path,"/bin/unsafe")){ st->mode = 0777; return 0; }
  return -1;
}
int readpassword(const char *prompt, char *out)
{
  (void)prompt;
  prompts++;
  strcpy(out, "test-password");
  return fail ? -1 : 0;
}
void scrub(void *p, unsigned int n) { memset(p,0,n); }
void printf(int fd, const char *fmt, ...) { (void)fd; (void)fmt; }
int doas(const char *path, char **args, const char *password)
{
  calls++;
  if(strcmp(path,expected) || strcmp(password,uid ? "test-password" : "")) return -1;
  if(argument ? (!args[1] || strcmp(args[1],argument) || args[2]) : args[1]!=0) return -1;
  return 0;
}

int main(void)
{
  char *power[] = {"doas","poweroff",0}, *shell[] = {"doas","-s",0};
  char *command[] = {"doas","-u","root","--","id","-u",0};
  char *wrong[] = {"doas","-u","alice","id",0};
  char *unsafe[] = {"doas","unsafe",0}, *relative[] = {"doas","./reboot",0};
  char *extra[] = {"doas","-s","id",0};
  expected = "/bin/halt";
  if(doas_main(2,power) || prompts!=1 || calls!=1) return 1;
  expected = "/bin/pksh";
  if(doas_main(2,shell) || prompts!=2 || calls!=2) return 2;
  expected = "/bin/id"; argument = "-u";
  if(doas_main(6,command) || prompts!=3 || calls!=3) return 3;
  if(doas_main(4,wrong)!=2 || doas_main(3,extra)!=2 || doas_main(2,unsafe)!=1 ||
     doas_main(2,relative)!=1 || prompts!=3 || calls!=3) return 4;
  fail = 1;
  if(doas_main(2,power)!=1 || prompts!=4 || calls!=3) return 5;
  uid = 0; fail = 0; expected = "/bin/halt"; argument = 0;
  if(doas_main(2,power) || prompts!=4 || calls!=4) return 6;
  char *pkg[] = {"doas","pkg_add","hello",0};
  uid=1000; expected="/bin/pkg_add"; argument="hello";
  if(doas_main(3,pkg) || prompts!=5 || calls!=5) return 7;
  return 0;
}
