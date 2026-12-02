/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include "types.h"
#include "defs.h"
#include "param.h"
#include "mmu.h"
#include "proc.h"
#include "kassert.h"

_Static_assert(sizeof(struct proc) <= PGSIZE, "process record exceeds a page");
_Static_assert(PROCARGV_MAX <= PGSIZE, "process arguments exceed a page");

/* callers serialize slot allocation iteration and release with ptable.lock */
/* limit is one past the highest occupied slot */
struct proc*
procslotnext(struct proc **slots, int *cursor, int limit)
{
  while(*cursor < limit){
    struct proc *p = slots[(*cursor)++];
    if(p)
      return p;
  }
  return 0;
}

struct proc*
procreserve(struct proc **slots, int *limit, struct proc *parent)
{
  struct proc *p;
  int free = -1, total = 0;
  uint owned = 0;
  int uid = parent ? parent->ruid : 0;
  int privileged = !parent || !parent->uid;

  for(int i = 0; i < *limit; i++){
    p = slots[i];
    if(!p){
      if(free < 0)
        free = i;
    } else {
      total++;
      if(p->ruid == uid)
        owned++;
    }
  }
  if(free < 0 && *limit < NPROC)
    free = *limit;
  if(free < 0 || (!privileged && total >= NPROC - NPROC_RESERVE) ||
     (uid && owned >= parent->procsoft))
    return 0;
  p = (struct proc*)kalloc();
  if(!p)
    return 0;
  memset(p, 0, PGSIZE);
  p->argvdata = kalloc();
  if(!p->argvdata){
    kfree((char*)p);
    return 0;
  }
  memset(p->argvdata, 0, PGSIZE);
  p->state = EMBRYO;
  p->slot = free;
  p->ruid = uid;
  if(parent){
    p->uid = parent->uid;
    p->suid = parent->suid;
    p->gid = parent->gid;
    p->rgid = parent->rgid;
    p->sgid = parent->sgid;
    p->credchanged = parent->credchanged;
  }
  p->procsoft = parent ? parent->procsoft : NPROC_UID;
  p->prochard = parent ? parent->prochard : NPROC_UID;
  slots[free] = p;
  if(free == *limit)
    (*limit)++;
  return p;
}

void
procslotfree(struct proc **slots, int *limit, struct proc *p)
{
  KASSERT(p->slot >= 0 && p->slot < NPROC && slots[p->slot] == p);
  KASSERT(p->state == EMBRYO || p->state == ZOMBIE);
  slots[p->slot] = 0;
  while(*limit && !slots[*limit-1])
    (*limit)--;
  kfree(p->argvdata);
  kfree((char*)p);
}
