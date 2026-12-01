/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#ifndef P9_INSTALL_SETS_H
#define P9_INSTALL_SETS_H
#include <stdio.h>
#include <string.h>
#include "../../include/p9newfs.h"

#define SET_COUNT 12
#define SET_BIT(i) (1U<<(i))
#define SET_ALL ((1U<<SET_COUNT)-1)
enum { SET_BASE, SET_EDITORS, SET_NETWORK, SET_X11, SET_XTERM, SET_WMAKER,
       SET_FVWM, SET_BROWSER, SET_UTILITIES, SET_MANUALS, SET_OKSH, SET_SDK };
static const char *const setnames[SET_COUNT] = {
  "base", "editors", "network", "x11", "xterm", "wmaker", "fvwm",
  "browser", "utilities", "manuals", "oksh", "sdk"
};
struct setsize { unsigned int blocks, inodes; };

static inline unsigned int
setdeps(unsigned int mask)
{
  if(mask & (SET_BIT(SET_WMAKER)|SET_BIT(SET_FVWM))) mask |= SET_BIT(SET_XTERM);
  if(mask & SET_BIT(SET_XTERM)) mask |= SET_BIT(SET_X11);
  if(mask & SET_BIT(SET_BROWSER)) mask |= SET_BIT(SET_NETWORK);
  return mask | SET_BIT(SET_BASE);
}

static inline unsigned int
settoggle(unsigned int mask, int id)
{
  if(id <= SET_BASE || id >= SET_COUNT) return mask;
  if(!(mask & SET_BIT(id))) return setdeps(mask | SET_BIT(id));
  mask &= ~SET_BIT(id);
  if(id == SET_X11) mask &= ~SET_BIT(SET_XTERM);
  if(id == SET_X11 || id == SET_XTERM) mask &= ~(SET_BIT(SET_WMAKER)|SET_BIT(SET_FVWM));
  if(id == SET_NETWORK) mask &= ~SET_BIT(SET_BROWSER);
  return mask;
}

static inline unsigned int
setprofile(int profile)
{
  switch(profile){
  case 0: return SET_BIT(SET_BASE);
  case 1: return SET_ALL & ~SET_BIT(SET_SDK);
  case 2: return SET_BIT(SET_BASE)|SET_BIT(SET_EDITORS)|SET_BIT(SET_NETWORK)|SET_BIT(SET_UTILITIES)|SET_BIT(SET_MANUALS);
  case 3: return SET_ALL;
  default: return SET_BIT(SET_BASE);
  }
}

static inline int
setnumber(const char **s, unsigned int max, unsigned int *out)
{
  unsigned int n = 0;
  const char *p = *s;
  if(*p < '0' || *p > '9') return -1;
  while(*p >= '0' && *p <= '9'){
    unsigned int digit = *p++ - '0';
    if(digit > max || n > (max-digit)/10) return -1;
    n = n*10 + digit;
  }
  *s = p;
  *out = n;
  return 0;
}

static inline int
setread(FILE *f, struct setsize sizes[SET_COUNT])
{
  char line[80];
  if(!fgets(line, sizeof(line), f) || strcmp(line, "P9SETS1\n")) return -1;
  for(int i = 0; i < SET_COUNT; i++){
    size_t n = strlen(setnames[i]);
    if(!fgets(line, sizeof(line), f) || strncmp(line, setnames[i], n) || line[n] != ' ')
      return -1;
    const char *p = line+n+1;
    if(setnumber(&p, 262144, &sizes[i].blocks) || !sizes[i].blocks || *p++ != ' ' ||
       setnumber(&p, 65536, &sizes[i].inodes) || !sizes[i].inodes || strcmp(p, "\n"))
      return -1;
  }
  return fgetc(f) == EOF && !ferror(f) ? 0 : -1;
}

static inline struct setsize
setbudget(unsigned int mask, const struct setsize sizes[SET_COUNT])
{
  struct setsize total = {256, 32};
  for(int i = 0; i < SET_COUNT; i++)
    if(mask & SET_BIT(i)){
      total.blocks += sizes[i].blocks;
      total.inodes += sizes[i].inodes;
    }
  return total;
}

static inline int
setfits(unsigned int sectors, int rockfs, struct setsize total)
{
  unsigned int part = p9f_partition(sectors);
  if(part < P9J_RESERVED + P9F_SPB) return 0;
  unsigned int limit = part-P9J_RESERVED;
  unsigned int blocks = rockfs ? p9f_crcblocks(limit) : limit/P9F_SPB;
  if(!blocks) return 0;
  unsigned int groups = p9f_groups(blocks);
  if(total.inodes > groups*P9F_IPG-12) return 0;
  for(unsigned int g = 0; g < groups; g++){
    unsigned int used = p9f_metadata(g,groups)+(g==0?3:0);
    if(blocks < used) return 0;
    blocks -= used;
  }
  return total.blocks <= blocks;
}
#endif
