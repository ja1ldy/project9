/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include "types.h"
#include "defs.h"
#include "param.h"
#include "mmu.h"
#include "proc.h"

_Static_assert(NOFILE * sizeof(struct file*) <= PGSIZE, "descriptor table exceeds a page");

void
fdinit(struct proc *p)
{
  memset(p->fdinline, 0, sizeof(p->fdinline));
  memset(p->closeexec, 0, sizeof(p->closeexec));
  p->ofile = p->fdinline;
  p->fdcap = FD_INLINE;
  p->fdsoft = p->fdhard = NOFILE;
}

int
fdensure(struct proc *p, int fd)
{
  struct file **table;

  if(fd < 0 || fd >= NOFILE)
    return -1;
  if(fd < p->fdcap)
    return 0;
  if(p->ofile == p->fdinline){
    table = (struct file**)kalloc();
    if(!table)
      return -1;
    memset(table, 0, PGSIZE);
    memmove(table, p->ofile, p->fdcap * sizeof(*table));
    p->ofile = table;
  }
  p->fdcap = NOFILE;
  return 0;
}

void
fdfree(struct proc *p)
{
  if(p->ofile != p->fdinline)
    kfree((char*)p->ofile);
  fdinit(p);
}
