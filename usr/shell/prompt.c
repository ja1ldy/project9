#include "sh.h"
#include "p9hostio.h"

int
sh_prompt(char *buf, int cap, int more)
{
  char host[P9_HOSTNAME_MAX+1], fallback[P9_HOSTNAME_MAX+3];
  const char *p = lookvar(more ? "PS2" : "PS1");
  int n = 0;
  if(!p){
    if(more) p = "> ";
    else {
      p9_read_hostname(host);
      while(n < cap-3 && host[n] && host[n] != '.'){
        fallback[n] = host[n];
        n++;
      }
      fallback[n++] = getuid() ? '$' : '#';
      fallback[n++] = ' ';
      fallback[n] = 0;
      p = fallback;
    }
  }
  n = 0;
  while(*p && n < cap-1){
    unsigned char c = *p++;
    buf[n++] = c >= 32 && c < 127 ? c : '?';
  }
  if(cap > 0) buf[n] = 0;
  return n;
}
