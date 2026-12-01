/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "types.h"
#include "defs.h"
#include "param.h"
#include "mmu.h"
#include "proc.h"
#include "fs.h"
#include "stat.h"
#include "mode.h"
#include "spinlock.h"
#include "sleeplock.h"
#include "file.h"
#include "fcntl.h"
#include "p9abi.h"
#include "syscall.h"
#include "pledge.h"

/* inode references prevent authorization from following a reused inode number */
int
unveilperm(struct proc *p, struct inode *ip, int need)
{
  if(!p->unveiled)
    return 1;
  if(ip->type != T_FILE || (ip->flags & (I_SHADOW | I_SYMLINK)))
    return 0;
  for(int i = 0; i < UNVEIL_MAX; i++)
    if(p->unveilrules[i].ip == ip)
      return p->unveilrules[i].mask && (p->unveilrules[i].mask & need) == (uint)need;
  return 0;
}

/* caller holds the inode lock and a transaction */
int
unveiladd(struct proc *p, struct inode *ip, uint mask)
{
  struct unveilrule *slot = 0, *r;

  if(p->unveillocked)
    return -P9_EPERM;
  if(mask & ~(M_READ | M_EXEC) || ip->type != T_FILE ||
     (ip->flags & (I_SHADOW | I_SYMLINK)))
    return -P9_EINVAL;
  if(mask && !inodeaccess(ip, mask))
    return -P9_EACCES;
  for(r = p->unveilrules; r < p->unveilrules + UNVEIL_MAX; r++){
    if(r->ip == ip){
      if(mask & ~r->mask)
        return -P9_EPERM;
      r->mask = mask;
      return 0;
    }
    if(!r->ip && !slot)
      slot = r;
  }
  if(!slot)
    return -P9_ENOSPC;
  slot->ip = idup(ip);
  slot->mask = mask;
  p->unveiled = 1;
  return 0;
}

void
unveilclone(struct proc *to, struct proc *from)
{
  to->unveiled = from->unveiled;
  to->unveillocked = from->unveiled;
  for(int i = 0; i < UNVEIL_MAX; i++){
    to->unveilrules[i] = from->unveilrules[i];
    if(to->unveilrules[i].ip)
      idup(to->unveilrules[i].ip);
  }
}

void
unveilfree(struct proc *p)
{
  for(int i = 0; i < UNVEIL_MAX; i++){
    if(p->unveilrules[i].ip){
      begin_op();
      iput(p->unveilrules[i].ip);
      end_op();
    }
    p->unveilrules[i].ip = 0;
  }
}

/* only audited pathname consumers may pass this gate */
int
unveilallows(int num, int arg)
{
  switch(num){
  case SYS_unveil: case SYS_pledge: case SYS_exec: case SYS_execve:
  case SYS_statx: case SYS_statx2: case SYS_lstatx: case SYS_lstatx2:
  case SYS_fork: case SYS_wait: case SYS_waitpid:
    return 1;
  case SYS_open:
    return !(arg & ~(O_NONBLOCK | O_CLOEXEC | O_NOFOLLOW));
  case SYS_access:
    return !(arg & ~(M_READ | M_EXEC));
  case SYS_ioctl:
    return 0;
  default:
    return pledgeallows(PROM_STDIO, num, arg);
  }
}
