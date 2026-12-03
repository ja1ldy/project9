/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include "types.h"
#include "defs.h"
#include "memlayout.h"
#include "mmu.h"
#include "gm45-ggtt.h"

int
gm45ggttinit(struct gm45ggtt *g, volatile uint *pte, uint entries)
{
  if(g->pte || !pte || !entries || entries > 131072U)
    return -1;
  g->pte = pte;
  g->entries = entries;
  return 0;
}

static struct gm45ggttobject *
lookup(struct gm45ggtt *g, uint id)
{
  if(id)
    for(uint i = 0; i < GM45_GGTT_OBJECTS; i++)
      if(g->objects[i].id == id)
        return &g->objects[i];
  return 0;
}

const struct gm45ggttobject *
gm45ggttget(struct gm45ggtt *g, uint id)
{
  return lookup(g, id);
}

static uint
original(uint backing, uint index)
{
  return backing ? (backing+index*PGSIZE) | 1U : 0;
}

static int
claimed(const struct gm45ggtt *g, uint index)
{
  for(uint i = 0; i < GM45_GGTT_OBJECTS; i++){
    const struct gm45ggttobject *o = &g->objects[i];
    if(o->state != GGTT_FREE && index >= o->start && index-o->start < o->count)
      return 1;
  }
  return 0;
}

/* reserve only a caller qualified interval even before its ptes change */
uint
gm45ggttreserve(struct gm45ggtt *g, uint first, uint end, uint count,
                uint align, uint backing,
                int (*allowed)(const volatile uint *, uint, uint), const volatile uint *cookie)
{
  struct gm45ggttobject *o = 0;
  uint run = 0;

  if(!g->pte || first > end || end > g->entries || !count ||
     count > end-first || count > GM45_GGTT_MAX_PAGES || !align ||
     (align & (align-1)) || (backing & (PGSIZE-1)) ||
     (backing && end-1 > (~0U-backing)/PGSIZE) || g->nextid == ~0U)
    return 0;
  for(uint i = 0; i < GM45_GGTT_OBJECTS; i++)
    if(g->objects[i].state == GGTT_FREE){
      o = &g->objects[i];
      break;
    }
  if(!o)
    return 0;
  for(uint i = end; i > first; ){
    i--;
    run = !claimed(g, i) && g->pte[i] == original(backing, i) ? run+1 : 0;
    if(run >= count && !(i & (align-1)) && (!allowed || allowed(cookie, i, count))){
      o->id = ++g->nextid;
      o->start = i;
      o->count = count;
      o->backing = backing;
      o->state = GGTT_RESERVED;
      return o->id;
    }
  }
  return 0;
}

static void
freepages(struct gm45ggttobject *o)
{
  while(o->allocated){
    o->allocated--;
    kfree(o->pages[o->allocated]);
    o->pages[o->allocated] = 0;
  }
}

int
gm45ggttalloc(struct gm45ggtt *g, uint id)
{
  struct gm45ggttobject *o = lookup(g, id);

  if(!o || o->state != GGTT_RESERVED ||
     freemem() < (int)(o->count*PGSIZE + 8U*1024*1024))
    return -1;
  while(o->allocated < o->count){
    char *p = kalloc();
    if(!p){
      freepages(o);
      return -1;
    }
    memset(p, 0, PGSIZE);
    o->pages[o->allocated++] = p;
  }
  o->state = GGTT_READY;
  return 0;
}

/* restore the exact verified original ptes before returning any backing pages */
static void
restore(struct gm45ggtt *g, const struct gm45ggttobject *o, uint count)
{
  for(uint i = 0; i < count; i++)
    g->pte[o->start+i] = original(o->backing, o->start+i);
  for(uint i = 0; i < count; i++)
    if(g->pte[o->start+i] != original(o->backing, o->start+i))
      panic("gm45: GTT rollback failed; reboot with fb=vesa");
}

int
gm45ggttbind(struct gm45ggtt *g, uint id)
{
  struct gm45ggttobject *o = lookup(g, id);

  if(!o || o->state != GGTT_READY)
    return -1;
  for(uint i = 0; i < o->count; i++)
    if(g->pte[o->start+i] != original(o->backing, o->start+i))
      return -1;
  /* no direct map access to these pages after the uncached aperture is published */
#ifndef P9_GM45_HOST_TEST
  asm volatile("wbinvd" ::: "memory");
#endif
  for(uint i = 0; i < o->count; i++){
    uint entry = V2P(o->pages[i]) | 1U;
    g->pte[o->start+i] = entry;
    if(g->pte[o->start+i] != entry){
      restore(g, o, i+1);
      return -1;
    }
  }
  o->state = GGTT_BOUND;
  return 0;
}

int
gm45ggttpin(struct gm45ggtt *g, uint id)
{
  struct gm45ggttobject *o = lookup(g, id);

  if(!o || o->state != GGTT_BOUND)
    return -1;
  o->state = GGTT_PINNED;
  return 0;
}

/* the caller must have stopped all consumers before releasing a bound object */
int
gm45ggttrelease(struct gm45ggtt *g, uint id)
{
  struct gm45ggttobject *o = lookup(g, id);

  if(!o || o->state == GGTT_PINNED)
    return -1;
  if(o->state == GGTT_BOUND){
    for(uint i = 0; i < o->count; i++)
      if(g->pte[o->start+i] != (V2P(o->pages[i]) | 1U))
        panic("gm45: GTT ownership changed; reboot with fb=vesa");
    restore(g, o, o->count);
  }
  freepages(o);
  memset(o, 0, sizeof(*o));
  return 0;
}
