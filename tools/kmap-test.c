/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include <setjmp.h>
#include "types.h"
#include "mmu.h"
#include "memlayout.h"
#include "defs.h"

extern int puts(const char *);
extern void abort(void) __attribute__((noreturn));
#define CHECK(x) do { if(!(x)){ puts("kernel map test failed at " #x); abort(); } } while(0)
static pde_t master[NPDENTRIES], first[NPDENTRIES], second[NPDENTRIES];
static jmp_buf rejected;
static int expect_reject;

void
kassert_fail(const char *expr, const char *file, int line)
{
  (void)file;
  (void)line;
  if(expect_reject)
    longjmp(rejected, 1);
  puts(expr);
  abort();
}

int
main(void)
{
  uint base = PDX(KERNBASE), pages = 0;
  CHECK(kmapallowed(0, PGSIZE, PTE_U, 1));
  CHECK(kmapallowed(KERNBASE-PGSIZE, PGSIZE, PTE_U, 1));
  CHECK(!kmapallowed(KERNBASE-PGSIZE, PGSIZE+1, PTE_W, 0));
  CHECK(!kmapallowed(KERNBASE, PGSIZE, PTE_U, 0));
  CHECK(kmapallowed(KERNBASE, PGSIZE, PTE_W, 0));
  CHECK(!kmapallowed(KERNBASE, PGSIZE, PTE_W, 1));
  CHECK(!kmapallowed(FB_VIRT, PGSIZE, PTE_W, 1));
  CHECK(!kmapallowed(0, 0, PTE_U, 1));
  first[0] = 0x1007;
  second[0] = 0x2007;
  for(uint i = base; i < PDX(IO_VIRT); i++){
    master[i] = (i-base+4)*PGSIZE | PTE_P | PTE_W;
    pages++;
  }
  master[PDX(KSTACK_VIRT)] = 0x100003;
  master[PDX(KSTACK_END)] = 0x101003;
  master[PDX(FB_VIRT)] = 0x102003;
  master[NPDENTRIES-1] = 0x103003;
  kmapattach(first, master);
  master[base] |= 0x20;
  kmapattach(second, master);
  first[base+1] |= 0x20;
  CHECK(first[0] == 0x1007 && second[0] == 0x2007);
  for(uint i=base; i<NPDENTRIES; i++)
    CHECK((first[i] & ~0x20U) == (master[i] & ~0x20U) && second[i] == master[i]);
  kmapdetach(first, master);
  for(uint i=base; i<NPDENTRIES; i++) CHECK(!first[i] && second[i] == master[i]);
  CHECK(first[0] == 0x1007);
  kmapdetach(second, master);
  CHECK(second[0] == 0x2007 && master[base] && pages == PHYSTOP/(1U<<PDXSHIFT));
  expect_reject = 1;
  master[base] |= PTE_U;
  if(!setjmp(rejected)){
    kmapattach(first, master);
    CHECK(0);
  }
  master[base] &= ~PTE_U;
  master[base] |= PTE_PS;
  if(!setjmp(rejected)){
    kmapattach(first, master);
    CHECK(0);
  }
  master[base] &= ~PTE_PS;
  kmapattach(first, master);
  first[base] ^= PGSIZE;
  if(!setjmp(rejected)){
    kmapdetach(first, master);
    CHECK(0);
  }
  first[base] ^= PGSIZE;
  expect_reject = 0;
  kmapdetach(first, master);
  puts("shared supervisor tables isolation accessed bits ownership and seal tests passed");
  return 0;
}
