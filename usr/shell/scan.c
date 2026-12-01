/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include "sh.h"
#include "user.h"

/* match substitution boundaries without treating inner quotes as outer quotes */
const char *
sh_subend(const char *p, int depth)
{
  int q = 0, group = 0, start = 1;
  const char *end;

  if(depth >= SH_SUBDEPTH || *p == '(')
    return 0;
  for(; *p; p++){
    if(*p == '\\' && q != '\''){
      if(!p[1])
        return 0;
      p++;
      if(*p != '\n')
        start = 0;
      continue;
    }
    if(*p == '$' && p[1] == '(' && q != '\''){
      end = sh_subend(p+2, depth+1);
      if(!end)
        return 0;
      p = end;
      start = 0;
      continue;
    }
    if(q){
      if(*p == q)
        q = 0;
      continue;
    }
    if(*p == '\'' || *p == '"'){
      q = *p;
      start = 0;
    } else if(*p == '#' && start){
      while(*p && *p != '\n')
        p++;
      if(!*p)
        return 0;
    } else if(*p == '('){
      if(++group > 12)
        return 0;
      start = 1;
    } else if(*p == ')'){
      if(!group)
        return p;
      group--;
      start = 1;
    } else {
      start = strchr(" \t\r\n;&|<>", *p) != 0;
    }
  }
  return 0;
}
