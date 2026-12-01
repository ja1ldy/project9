/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "types.h"
#include "defs.h"
#include "memlayout.h"
#include "mmu.h"

static int
usercopy(pde_t *pgdir, void *buf, uint va, uint len, int write)
{
  char *bytes = buf, *pa;
  uint page, n;

  if(!len)
    return 0;
  if(va >= KERNBASE || len > KERNBASE-va)
    return -1;
  /* validate the entire range before modifying either buffer */
  for(page = PGROUNDDOWN(va); page < va+len; page += PGSIZE)
    if(!userpage(pgdir, page, write) || !uva2ka(pgdir, (char*)(uptr)page))
      return -1;
  while(len){
    page = PGROUNDDOWN(va);
    pa = uva2ka(pgdir, (char*)(uptr)page) + (va-page);
    n = PGSIZE - (va-page);
    if(n > len)
      n = len;
    if(write)
      memmove(pa, bytes, n);
    else
      memmove(bytes, pa, n);
    bytes += n;
    va += n;
    len -= n;
  }
  return 0;
}

int
copyin(pde_t *pgdir, void *buf, uint va, uint len)
{
  return usercopy(pgdir, buf, va, len, 0);
}

int
copyout(pde_t *pgdir, uint va, void *buf, uint len)
{
  return usercopy(pgdir, buf, va, len, 1);
}

/* the caller must discard the destination on failure */
int
copyinstr(pde_t *pgdir, char *dst, uint va, uint limit)
{
  uint page, n, used = 0;
  char *pa;

  if(!va || va >= KERNBASE || !limit)
    return -1;
  if(limit > KERNBASE-va)
    limit = KERNBASE-va;
  while(used < limit){
    page = PGROUNDDOWN(va);
    if(!userpage(pgdir, page, 0) || !(pa = uva2ka(pgdir, (char*)(uptr)page)))
      return -1;
    pa += va-page;
    n = PGSIZE-(va-page);
    if(n > limit-used)
      n = limit-used;
    while(n--){
      if(!(dst[used] = *pa++))
        return used;
      used++;
      va++;
    }
  }
  return -1;
}
