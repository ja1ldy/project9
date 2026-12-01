/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "types.h"
#include "defs.h"
#include "param.h"
#include "mmu.h"
#include "proc.h"
#include "exec_layout.h"

extern int puts(const char *);
extern void abort(void) __attribute__((noreturn));
#define CHECK(x) do { if(!(x)){ puts("kernel canary failed at " #x); abort(); } } while(0)

static int ready, calls;
static uint word = 0x23456789;

int
randombytes(void *dst, int len)
{
  CHECK(len == sizeof(uint));
  calls++;
  if(!ready)
    return -1;
  *(uint*)dst = word;
  return 0;
}

void panic(const char *message) { puts(message); abort(); }

int
main(void)
{
  static struct proc p, child;

  kguardseed(&p);
  CHECK(!p.kguardseeded && p.kguard == EXEC_GUARD_FALLBACK && calls == 1);
  ready = 1;
  kguardseed(&p);
  CHECK(p.kguardseeded && p.kguard == 0x23456700 && calls == 2);
  word = 0xabcdef12;
  kguardseed(&p);
  CHECK(p.kguard == 0x23456700 && calls == 2);
  kguardseed(&child);
  CHECK(child.kguardseeded && child.kguard == 0xabcdef00 && calls == 3);
  puts("kernel process canary seed fallback and stable lifetime tests passed");
  return 0;
}
