/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "../mm/kstack.c"

extern int puts(const char *);
extern void abort(void) __attribute__((noreturn));
#define CHECK(x) do { if(!(x)){ puts("kernel stack test failed at " #x); abort(); } } while(0)

static uint busy[NPROC];
static int fail, count;
static pde_t first[NPDENTRIES], second[NPDENTRIES];
static struct proc procs[NPROC];

void
kassert_fail(const char *expr, const char *file, int line)
{
  (void)file;
  (void)line;
  puts(expr);
  abort();
}

char*
kalloc(void)
{
  if(fail)
    return 0;
  for(int i = 0; i < NPROC; i++){
    if(!busy[i]){
      busy[i] = 1;
      count++;
      return P2V(0x100000 + i * PGSIZE);
    }
  }
  return 0;
}

void
kfree(char *page)
{
  uint pa = V2P(page), slot = (pa - 0x100000) / PGSIZE;

  CHECK(pa >= 0x100000 && !(pa % PGSIZE) && slot < NPROC && busy[slot]);
  busy[slot] = 0;
  count--;
}

int
main(void)
{
  uint index = PDX(KSTACK_VIRT);
  uint other = PDX(KERNBASE);

  first[other] = 0x123003;
  kstackattach(first);
  kstackattach(second);
  CHECK(first[index] == second[index]);
  CHECK(PTE_FLAGS(first[index]) == (PTE_P | PTE_W));
  fail = 1;
  CHECK(!kstackalloc(0) && !stacks[0] && !stacks[1] && !count);
  fail = 0;
  for(int i = 0; i < NPROC; i++){
    struct proc *p = &procs[i];
    p->slot = i;
    p->pgdir = second;
    p->kstack = kstackalloc(i);
    CHECK((uptr)p->kstack == KSTACK_VIRT + (2*i+1)*PGSIZE);
    CHECK(!stacks[2*i] && PTE_FLAGS(stacks[2*i+1]) == (PTE_P | PTE_W));
    kstackcheck(p);
    CHECK(kstackptr(p, (uptr)p->kstack, PGSIZE) == P2V(0x100000+i*PGSIZE));
    CHECK(kstackptr(p, (uptr)p->kstack+PGSIZE-1, 1) == P2V(0x100000+(i+1)*PGSIZE-1));
    CHECK(!kstackptr(p, (uptr)p->kstack-1, 1));
    CHECK(!kstackptr(p, (uptr)p->kstack+PGSIZE-1, 2));
    CHECK(!kstackptr(p, (uptr)p->kstack+PGSIZE, 1));
    CHECK(!kstackptr(p, (uptr)p->kstack, ~0U));
  }
  CHECK(count == NPROC);
  for(int i = NPROC * 2; i < NPTENTRIES; i++)
    CHECK(!stacks[i]);
  /* detaching one address space must not change the shared mappings */
  first[index] |= 0x20;
  kstackdetach(first);
  CHECK(!first[index] && first[other] == 0x123003 && second[index]);
  CHECK(count == NPROC && stacks[1]);
  kstackcheck(&procs[0]);
  kstackdetach(first);
  for(int i = 0; i < NPROC; i++){
    struct proc *p = &procs[i];
    stacks[2*i+1] |= 0x60;
    kstackfree(p);
    CHECK(!p->kstack && !stacks[2*i] && !stacks[2*i+1]);
  }
  CHECK(!count);
  procs[7].kstack = kstackalloc(7);
  CHECK(kstackptr(&procs[7], (uptr)procs[7].kstack, PGSIZE) == P2V(0x100000));
  CHECK(!stacks[14]);
  kstackfree(&procs[7]);
  kstackdetach(second);
  CHECK(!second[index] && !count);
  puts("kernel stack guard layout shared table lifetime allocation failure and slot reuse tests passed");
  return 0;
}
