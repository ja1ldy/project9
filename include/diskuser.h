/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#ifndef P9_DISKUSER_H
#define P9_DISKUSER_H

#include "types.h"
#include "user.h"
#include "diskctl.h"

int diskctl(int, int, int, int, void *);
int installmount(int, int);
int disksync(void);
int symlink(const char *, const char *);
int fchmod(int, int);

static inline int
diskid(const char *name, int part)
{
  uint id = 0;
  int type;

  if(strlen(name) >= 5 && name[0] == '/' && name[1] == 'd' && name[2] == 'e' && name[3] == 'v' && name[4] == '/')
    name += 5;
  if(name[0] == 'u' && name[1] == 's' && name[2] == 'b'){
    type = DC_USB;
    name += 3;
  } else {
    if((name[0] != 'h' && name[0] != 's') || name[1] != 'd') return -1;
    type = name[0] == 's' ? DC_AHCI : DC_ATA;
    name += 2;
  }
  if(*name < '0' || *name > '9')
    return -1;
  for(; *name >= '0' && *name <= '9'; name++){
    id = 10*id + *name-'0';
    if(id >= DC_MAX)
      return -1;
  }
  if(part ? (strcmp(name, "a") && strcmp(name, "p1")) : *name)
    return -1;
  if(type == DC_USB) return id < DC_MAX-DC_USB_BASE ? (int)id+DC_USB_BASE : -1;
  return type == DC_AHCI ? (id < DC_USB_BASE-4 ? (int)id+4 : -1) : id < 4 ? (int)id : -1;
}

static inline int
dcompare(const void *a, const void *b, uint n)
{
  const uchar *x = a, *y = b;
  while(n--){
    if(*x++ != *y++)
      return 1;
  }
  return 0;
}

static inline uint
dget(const uchar *p, uint n)
{
  uint a = 0;
  for(uint j = 0; j < n; j++)
    a |= (uint)p[j] << (j*8);
  return a;
}

static inline void
dput(uchar *p, uint v, uint n)
{
  for(uint j = 0; j < n; j++)
    p[j] = v >> (j*8);
}

#endif
