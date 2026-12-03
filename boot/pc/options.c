/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "loader.h"

static int
token(const char *s, unsigned int n, const char *word)
{
  unsigned int i;
  for(i = 0; i < n && word[i] && s[i] == word[i]; i++)
    ;
  return i == n && !word[i];
}

int
bootparse(const char *line, struct bootopts *out, int *text)
{
  struct bootopts o = {BOOTOPTS_MAGIC, 0, BOOT_LOG_DEFAULT};
  const char *p = line, *start;
  unsigned int n;
  int action, txt = 0, seenlevel = 0;

  while(*p == ' ') p++;
  start = p;
  while(*p && *p != ' ') p++;
  n = p - start;
  if(token(start, n, "boot")) action = BOOT_DISK;
  else if(token(start, n, "live")) action = BOOT_LIVE;
  else if(token(start, n, "ram")) action = BOOT_RAM;
  else if(token(start, n, "text")) { action = BOOT_DISK; txt = 1; }
  else if(token(start, n, "textram")) { action = BOOT_RAM; txt = 1; }
  else return 0;

  while(*p){
    while(*p == ' ') p++;
    if(!*p) break;
    start = p;
    while(*p && *p != ' ') p++;
    n = p - start;
    if(token(start, n, "smp=off")){
      if(o.flags & BOOT_NOSMP) return -1;
      o.flags |= BOOT_NOSMP;
      continue;
    }
    if(token(start, n, "ro")){
      if(o.flags & BOOT_ROOT_RO) return -1;
      o.flags |= BOOT_ROOT_RO;
      continue;
    }
    if(token(start, n, "data=noexec")){
      if(o.flags & BOOT_DATA_NOEXEC) return -1;
      o.flags |= BOOT_DATA_NOEXEC;
      continue;
    }
    if(token(start, n, "fb=native") || token(start, n, "fb=gm45") ||
       token(start, n, "fb=vesa")){
      if(txt || (o.flags & BOOT_FB_MASK)) return -1;
      if(token(start, n, "fb=gm45")) o.flags |= BOOT_FB_GM45;
      else if(token(start, n, "fb=native")) o.flags |= BOOT_FB_NATIVE;
      else o.flags |= BOOT_FB_VESA;
      continue;
    }
    if(seenlevel++) return -1;
    if(token(start, n, "quiet")) o.loglevel = 4;
    else if(token(start, n, "verbose")) o.loglevel = 7;
    else if(token(start, n, "debug")) { o.loglevel = 7; o.flags |= BOOT_DEBUG; }
    else if(n == 10 && token(start, 9, "loglevel=") && start[9] >= '0' && start[9] <= '7')
      o.loglevel = start[9] - '0';
    else return -1;
  }
  *out = o;
  *text = txt;
  return action + 1;
}
