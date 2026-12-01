/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#ifndef P9_NEWFS_H
#define P9_NEWFS_H
#include "p9journal.h"
#define P9F_BLOCK 4096U
#define P9F_SPB 8U
#define P9F_BPG 32768U
#define P9F_IPG 1024U
#define P9F_ITABLE (P9F_IPG*128/P9F_BLOCK)
#define P9F_GD 32U

static inline unsigned int p9f_groups(unsigned int blocks)
{
  return (blocks-1)/P9F_BPG+1;
}
static inline unsigned int p9f_gdt(unsigned int groups)
{
  return (groups*P9F_GD+P9F_BLOCK-1)/P9F_BLOCK;
}
static inline int p9f_power(unsigned int n, unsigned int base)
{
  if(!n) return 0;
  while(n>1 && n%base==0) n/=base;
  return n==1;
}
static inline int p9f_backup(unsigned int group)
{
  return group<2 || p9f_power(group,3) || p9f_power(group,5) || p9f_power(group,7);
}
static inline unsigned int p9f_metadata(unsigned int group, unsigned int groups)
{
  return P9F_ITABLE+2+(p9f_backup(group)?1+p9f_gdt(groups):0);
}
static inline unsigned int p9f_partition(unsigned int sectors)
{
  if(sectors<=P9J_RESERVED) return 0;
  unsigned int blocks=(sectors-P9J_RESERVED)/P9F_SPB;
  if(!blocks) return 0;
  unsigned int groups=p9f_groups(blocks), last=groups-1;
  if(blocks-last*P9F_BPG<=p9f_metadata(last,groups)+(last==0?3:0)){
    if(!last) return 0;
    blocks=last*P9F_BPG;
  }
  return blocks*P9F_SPB+P9J_RESERVED;
}
#endif
