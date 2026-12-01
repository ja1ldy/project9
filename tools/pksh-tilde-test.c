/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "p9records.h"
int sh_interactive, sh_status, sh_poscount, sh_substatus, sh_pid, sh_lastjob, sh_noglob;
volatile int sh_interrupted;
char **sh_positionals;
int sh_glob(const char *s,const unsigned char *m,int len,char **w,int slots){(void)s;(void)m;(void)len;(void)w;(void)slots;return 0;}
int sh_capture(const char *s,unsigned int n,char *out,int cap){(void)s;(void)n;(void)out;(void)cap;return -1;}
int accountinfo(int uid, void *out){(void)uid;(void)out;return -1;}
int pwlookup(int uid, const char *name, struct p9_pwrecord *r){
  if(uid != -1 || strcmp(name,"root")) return -1;
  *r=(struct p9_pwrecord){0,0,"root","/root"};return 0;
}
void p9_test_printf(int fd,const char *fmt,...){va_list ap;va_start(ap,fmt);vdprintf(fd,fmt,ap);va_end(ap);}
int setvar(const char*,const char*,int);
char *expand_word(const char*);
int expand_args(char*,char**,int);
static void expect(const char *input,const char *out){char *p=expand_word(input);assert(p && !strcmp(p,out));free(p);}
int main(void){
  assert(setvar("HOME","/home/a b",1)==0);
  expect("~","/home/a b");expect("~/.pksh_history","/home/a b/.pksh_history");expect("~root/bin","/root/bin");expect("~nobody/x","~nobody/x");expect("'~'/file","~/file");expect("\\~/file","~/file");expect("\"~\"/file","~/file");
  char *args[2];assert(expand_args("~/a",args,2)==1 && !strcmp(args[0],"/home/a b/a"));free(args[0]);
  char *pos[]={"script","one","two","three","four","five","six","seven","eight","nine","ten",0};
  sh_positionals=pos;sh_poscount=11;sh_status=7;
  expect("${10}","ten");expect("${1}","one");expect("${0}","script");
  expect("${#}","10");expect("${?}","7");expect("${11}","");
  puts("tilde and braced positional expansion tests passed");return 0;
}
