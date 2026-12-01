/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "types.h"
#include "param.h"
#include "mmu.h"
#include "memlayout.h"
#include "filemap.h"
#include "exec_layout.h"

/* choose a power of two within the available virtual address range */
uint
execstackgap(uint image, uint random)
{
  uint slots = EXEC_STACK_SLOTS;
  uint limit = FILEMAP_BASE - (USTACKPAGES + 1) * PGSIZE;

  if(image >= limit)
    return 0;
  while((slots - 1) * PGSIZE >= limit - image)
    slots >>= 1;
  return (random & (slots - 1)) * PGSIZE;
}

uint
execguard(uint random)
{
  uint guard = random & ~255U;

  return guard ? guard : EXEC_GUARD_FALLBACK;
}

/* search a randomized starting point then retry the lower range */
uint
execmapfind(const struct filemap *maps, uint count, uint rounded, uint random)
{
  uint low, hi, next, slots;
  int pass;

  if(!rounded || rounded % PGSIZE || rounded > FB_USER - FILEMAP_BASE)
    return 0;
  slots = (FB_USER - FILEMAP_BASE - rounded) / PGSIZE + 1;
  low = FILEMAP_BASE + (random % slots) * PGSIZE;
  for(pass = 0; pass < 2; pass++, low = FILEMAP_BASE){
    while(rounded <= FB_USER - low){
      hi = low + rounded;
      next = low;
      for(uint i = 0; i < count; i++){
        const struct filemap *m = &maps[i];
        if(m->length && m->start < hi && low < m->start + PGROUNDUP(m->length)){
          next = m->start + PGROUNDUP(m->length);
          break;
        }
      }
      if(next == low)
        return low;
      low = next;
    }
  }
  return 0;
}
