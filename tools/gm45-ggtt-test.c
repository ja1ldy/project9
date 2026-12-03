/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include "types.h"
#include "defs.h"
#include "memlayout.h"
#include "mmu.h"
#include "../drivers/graphics/intel/gm45-ggtt.h"

extern int puts(const char *);
extern void abort(void) __attribute__((noreturn));
#define CHECK(x) do { if(!(x)){ puts("ggtt check failed: " #x); abort(); } } while(0)

static struct gm45ggtt ggtt;
static uint ptes[128];
static char pages[64][PGSIZE] __attribute__((aligned(PGSIZE)));
static uint used[NELEM(pages)], live, budget;
static int available;

int
freemem(void)
{
  return available;
}

char *
kalloc(void)
{
  if(!budget)
    return 0;
  for(uint i = 0; i < NELEM(pages); i++)
    if(!used[i]){
      budget--;
      used[i] = 1;
      live++;
      memset(pages[i], 0xa5, PGSIZE);
      return pages[i];
    }
  return 0;
}

void
kfree(char *p)
{
  for(uint i = 0; i < NELEM(ptes); i++)
    CHECK(ptes[i] != (V2P(p) | 1U));
  for(uint i = 0; i < NELEM(pages); i++)
    if(p == pages[i]){
      CHECK(used[i] && live);
      used[i] = 0;
      live--;
      return;
    }
  CHECK(0);
}

void
panic(const char *why)
{
  puts(why);
  abort();
}

static int
unfenced(const volatile uint *fence, uint start, uint count)
{
  return start+count <= *fence || start > *fence;
}

static uint
reserve(uint first, uint end, uint count, uint align, uint backing)
{
  return gm45ggttreserve(&ggtt, first, end, count, align, backing, 0, 0);
}

static void
reset(void)
{
  memset(&ggtt, 0, sizeof(ggtt));
  memset(ptes, 0, sizeof(ptes));
  memset(used, 0, sizeof(used));
  live = 0;
  budget = NELEM(pages);
  available = 64*1024*1024;
  CHECK(!gm45ggttinit(&ggtt, ptes, NELEM(ptes)));
}

int
main(void)
{
  uint a, b, c, d, e, fence = 110;
  const struct gm45ggttobject *o;

  CHECK(gm45ggttinit(&ggtt, 0, 128) < 0);
  CHECK(gm45ggttinit(&ggtt, ptes, 0) < 0);
  CHECK(gm45ggttinit(&ggtt, ptes, 131073) < 0);
  reset();
  CHECK(gm45ggttinit(&ggtt, ptes, 128) < 0);
  CHECK(!reserve(0, 129, 1, 1, 0));
  CHECK(!reserve(4, 3, 1, 1, 0));
  CHECK(!reserve(0, 128, 0, 1, 0));
  CHECK(!reserve(0, 128, 129, 1, 0));
  CHECK(!reserve(128, 128, 1, 1, 0));
  CHECK(!reserve(0, 128, 1, 0, 0));
  CHECK(!reserve(0, 128, 1, 3, 0));
  CHECK(!reserve(0, 128, 1, 1, 0x1001U));
  CHECK(!reserve(0, 128, 1, 1, 0xfffff000U));
  CHECK(!gm45ggttget(&ggtt, 0));
  CHECK(gm45ggttrelease(&ggtt, 0) < 0);

  /* reservations are exclusive even while all ptes remain zero */
  a = reserve(16, 128, 17, 16, 0);
  b = reserve(16, 128, 17, 16, 0);
  c = reserve(16, 128, 17, 16, 0);
  CHECK(a && b && c && !reserve(16, 128, 17, 16, 0));
  CHECK(gm45ggttget(&ggtt, a)->start == 96);
  CHECK(gm45ggttget(&ggtt, b)->start == 64);
  CHECK(gm45ggttget(&ggtt, c)->start == 32);
  d = reserve(16, 128, 1, 1, 0);
  CHECK(d && !reserve(16, 128, 1, 1, 0));
  CHECK(!gm45ggttrelease(&ggtt, c));
  e = reserve(16, 128, 17, 16, 0);
  CHECK(e && e != c && gm45ggttget(&ggtt, e)->start == 32);
  CHECK(gm45ggttrelease(&ggtt, c) < 0 && !gm45ggttget(&ggtt, c));
  CHECK(!gm45ggttrelease(&ggtt, d) && !gm45ggttrelease(&ggtt, e));
  CHECK(gm45ggttbind(&ggtt, a) < 0 && gm45ggttpin(&ggtt, a) < 0);
  CHECK(!gm45ggttalloc(&ggtt, a) && !gm45ggttalloc(&ggtt, b));
  CHECK(live == 34 && gm45ggttalloc(&ggtt, a) < 0);
  o = gm45ggttget(&ggtt, a);
  for(uint i = 0; i < o->count; i++){
    CHECK(!ptes[o->start+i]);
    for(uint j = 0; j < PGSIZE; j++)
      CHECK(!o->pages[i][j]);
  }
  CHECK(!gm45ggttbind(&ggtt, a) && !gm45ggttbind(&ggtt, b));
  CHECK(gm45ggttbind(&ggtt, a) < 0);
  CHECK(!gm45ggttpin(&ggtt, a));
  CHECK(gm45ggttrelease(&ggtt, a) < 0 && gm45ggttpin(&ggtt, a) < 0);
  CHECK(!gm45ggttrelease(&ggtt, b) && live == 17);
  for(uint i = 0; i < NELEM(ptes); i++)
    CHECK(ptes[i] == (i >= o->start && i-o->start < o->count ?
                       V2P(o->pages[i-o->start]) | 1U : 0));
  b = reserve(16, 128, 17, 16, 0);
  CHECK(b && gm45ggttget(&ggtt, b)->start == 64);
  CHECK(!gm45ggttrelease(&ggtt, b));

  reset();
  a = reserve(0, 128, 8, 8, 0);
  available = 8*1024*1024;
  CHECK(gm45ggttalloc(&ggtt, a) < 0 && !live);
  available = 64*1024*1024;
  budget = 3;
  CHECK(gm45ggttalloc(&ggtt, a) < 0 && !live);
  CHECK(gm45ggttget(&ggtt, a)->state == GGTT_RESERVED);
  budget = 8;
  CHECK(!gm45ggttalloc(&ggtt, a));
  o = gm45ggttget(&ggtt, a);
  ptes[o->start] = 2;
  CHECK(gm45ggttbind(&ggtt, a) < 0);
  CHECK(!gm45ggttrelease(&ggtt, a) && !live && ptes[120] == 2);
  for(uint i = 0; i < NELEM(ptes); i++)
    CHECK(ptes[i] == (i == 120 ? 2U : 0U));

  reset();
  for(uint i = 0; i < NELEM(ptes); i++)
    ptes[i] = (0x31000000U+i*PGSIZE) | 1U;
  ptes[127] = 0xffffffedU;
  ptes[95] ^= PGSIZE;
  CHECK(!reserve(16, 127, 8, 8, 0));
  a = gm45ggttreserve(&ggtt, 16, 127, 16, 8, 0x31000000U, unfenced, &fence);
  CHECK(a && gm45ggttget(&ggtt, a)->start == 72);
  CHECK(!gm45ggttalloc(&ggtt, a) && !gm45ggttbind(&ggtt, a));
  CHECK(!gm45ggttrelease(&ggtt, a) && !live);
  for(uint i = 0; i < NELEM(ptes); i++){
    uint want = (0x31000000U+i*PGSIZE) | 1U;
    if(i == 95)
      want ^= PGSIZE;
    if(i == 127)
      want = 0xffffffedU;
    CHECK(ptes[i] == want);
  }
  ggtt.nextid = ~0U;
  CHECK(!reserve(16, 127, 1, 1, 0x31000000U));
  puts("gm45 GGTT ownership alignment exhaustion pinning stale handles and rollback tests passed");
  return 0;
}
