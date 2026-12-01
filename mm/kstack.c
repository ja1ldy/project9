/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "types.h"
#include "defs.h"
#include "param.h"
#include "memlayout.h"
#include "mmu.h"
#include "proc.h"
#include "kassert.h"

_Static_assert(KSTACKSIZE == PGSIZE, "kernel stack must occupy one page");
_Static_assert(NPROC * 2 < NPTENTRIES, "kernel stack window exhausted");
_Static_assert(KSTACK_VIRT % (1U << PDXSHIFT) == 0, "unaligned stack window");
_Static_assert(KSTACK_END == KSTACK_VIRT + (1U << PDXSHIFT), "invalid stack window");

/* never freed with a process page directory */
static pte_t stacks[NPTENTRIES] __attribute__((aligned(PGSIZE)));

void
kstackattach(pde_t *pgdir)
{
  KASSERT(!pgdir[PDX(KSTACK_VIRT)]);
  pgdir[PDX(KSTACK_VIRT)] = V2P(stacks) | PTE_P | PTE_W;
}

void
kstackdetach(pde_t *pgdir)
{
  pde_t *pde = &pgdir[PDX(KSTACK_VIRT)];

  if(*pde){
    KASSERT(PTE_ADDR(*pde) == V2P(stacks));
    *pde = 0;
  }
}

/* the process slot is reserved until its stack has been released */
char*
kstackalloc(int slot)
{
  char *page;
  uint entry;

  KASSERT(slot >= 0 && slot < NPROC);
  entry = 2 * slot + 1;
  KASSERT(!stacks[entry-1] && !stacks[entry]);
  if(!(page = kalloc()))
    return 0;
  stacks[entry] = V2P(page) | PTE_P | PTE_W;
  return (char*)(uptr)(KSTACK_VIRT + entry * PGSIZE);
}

/* scheduler reloads cr3 before entering a stack alias */
void
kstackcheck(struct proc *p)
{
  uint entry;
  pde_t pde;

  KASSERT(p->slot >= 0 && p->slot < NPROC);
  entry = 2 * p->slot + 1;
  KASSERT((uptr)p->kstack == KSTACK_VIRT + entry * PGSIZE);
  pde = p->pgdir[PDX(KSTACK_VIRT)];
  KASSERT(PTE_ADDR(pde) == V2P(stacks) &&
          (pde & (PTE_P | PTE_W | PTE_U | PTE_PS)) == (PTE_P | PTE_W));
  KASSERT(!stacks[entry-1] && !stacks[entry+1] &&
          (stacks[entry] & (PTE_P | PTE_W | PTE_U)) == (PTE_P | PTE_W));
}

/* foreign stacks are accessed only through the physical direct map */
void*
kstackptr(struct proc *p, uptr address, uint bytes)
{
  uptr base = (uptr)p->kstack;
  pte_t entry;

  if(!base || address < base || address - base >= PGSIZE ||
     bytes > PGSIZE - (address - base))
    return 0;
  entry = stacks[PTX(base)];
  KASSERT(entry & PTE_P);
  return (char*)P2V(PTE_ADDR(entry)) + (address - base);
}

void
kstackfree(struct proc *p)
{
  char *page = kstackptr(p, (uptr)p->kstack, PGSIZE);

  KASSERT(page && p->slot >= 0 && p->slot < NPROC);
  KASSERT((uptr)p->kstack == KSTACK_VIRT + (2 * p->slot + 1) * PGSIZE);
  stacks[PTX((uptr)p->kstack)] = 0;
  p->kstack = 0;
  kfree(page);
}
