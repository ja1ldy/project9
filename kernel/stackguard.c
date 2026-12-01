/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "types.h"
#include "defs.h"
#include "param.h"
#include "mmu.h"
#include "proc.h"
#include "exec_layout.h"
#define P9_RANDOM_KERNEL
#include "random.h"

/* only a new process or a fresh syscall entry can change its guard */
void
kguardseed(struct proc *p)
{
  uint word;

  if(p->kguardseeded)
    return;
  if(randombytes(&word, sizeof word) == 0){
    p->kguard = execguard(word);
    p->kguardseeded = 1;
  } else {
    p->kguard = EXEC_GUARD_FALLBACK;
  }
}

void __attribute__((noreturn))
__stack_chk_fail(void)
{
  panic("kernel stack canary mismatch");
}

void __attribute__((noreturn))
__stack_chk_fail_local(void)
{
  __stack_chk_fail();
}
