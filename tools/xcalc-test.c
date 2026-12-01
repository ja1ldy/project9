/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include <assert.h>
#include "../usr/x11/apps/native/xcalc/calc.h"
static void keys(struct calculator *c,const char *s){while(*s)calc_key(c,*s++);}
int main(void){
  struct calculator c;
  calc_reset(&c);keys(&c,"12.5+7.5=");assert(!strcmp(c.entry,"20"));
  keys(&c,"*3=");assert(!strcmp(c.entry,"60"));
  keys(&c,"/4=");assert(!strcmp(c.entry,"15"));
  keys(&c,"-20=");assert(!strcmp(c.entry,"-5"));
  keys(&c,"/0=");assert(c.error);keys(&c,"C5s\b");assert(!strcmp(c.entry,"0"));
  puts("calculator arithmetic and input tests passed");
}
