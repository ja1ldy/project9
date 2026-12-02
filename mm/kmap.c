/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include "types.h"
#include "mmu.h"
#include "memlayout.h"
#include "kassert.h"

int
kmapallowed(uptr va, uint size, int perm, int sealed)
{
  if(!size)
    return 0;
  if(va < KERNBASE)
    return size <= KERNBASE-va;
  return !sealed && !(perm & PTE_U);
}

/* the master owns every supervisor table for the lifetime of the kernel */
void
kmapattach(pde_t *pgdir, const pde_t *master)
{
  for(uint i = PDX(KERNBASE); i < NPDENTRIES; i++){
    pde_t entry = master[i];
    KASSERT(!pgdir[i] && !(entry & (PTE_U | PTE_PS)));
    pgdir[i] = entry;
  }
}

void
kmapdetach(pde_t *pgdir, const pde_t *master)
{
  for(uint i = PDX(KERNBASE); i < NPDENTRIES; i++){
    /* the cpu may set the accessed bit independently in each directory */
    KASSERT((pgdir[i] & ~0x20U) == (master[i] & ~0x20U));
    pgdir[i] = 0;
  }
}
