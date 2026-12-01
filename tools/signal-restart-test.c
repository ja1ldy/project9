/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "types.h"
#include "defs.h"
#include "param.h"
#include "mmu.h"
#include "proc.h"
#include "syscall.h"
#include "p9abi.h"
#include "traps.h"
#include "pledge.h"

extern int puts(const char *);
extern void abort(void) __attribute__((noreturn));
#define CHECK(x) do { if(!(x)){ puts("signal restart failed at " #x); abort(); } } while(0)

static struct proc p;
static uchar opcode[] = {0xcd, T_SYSCALL};
static int badcopy;

int
copyin(pde_t *pg, void *dst, uint addr, uint size)
{
  CHECK(pg == p.pgdir && addr == 0x1000 && size == 2);
  if(badcopy)
    return -1;
  memmove(dst, opcode, size);
  return 0;
}

int
main(void)
{
  struct trapframe tf = { .trapno = T_SYSCALL, .cs = DPL_USER,
                          .eip = 0x1002, .eax = (uint)-P9_EINTR, .esp = 0x8000 };
  struct trapframe original = tf;
  CHECK(sigrestartable(SYS_waitpid, 0));
  CHECK(sigrestartable(SYS_read, 1) && sigrestartable(SYS_write, 1));
  CHECK(!sigrestartable(SYS_read, 0) && !sigrestartable(SYS_write, 0));
  CHECK(!sigrestartable(SYS_poll, 1) && !sigrestartable(SYS_select, 1));
  CHECK(!sigrestartable(SYS_sleep, 1) && !sigrestartable(SYS_sigsuspend, 1));
  CHECK(!sigrestartable(SYS_connect, 1) && !sigrestartable(SYS_sigreturn, 1));
  CHECK(!sigrestartframe(&p, &tf, SYS_read, 0));
  CHECK(!memcmp(&tf, &original, sizeof(tf)));
  p.insignal = 1;
  CHECK(!sigrestartframe(&p, &tf, SYS_read, P9_SA_RESTART));
  p.insignal = 0; p.suspend_active = 1;
  CHECK(!sigrestartframe(&p, &tf, SYS_read, P9_SA_RESTART));
  p.suspend_active = 0;
  badcopy = 1;
  CHECK(!sigrestartframe(&p, &tf, SYS_read, P9_SA_RESTART));
  badcopy = 0; opcode[0] = 0x90;
  CHECK(!sigrestartframe(&p, &tf, SYS_read, P9_SA_RESTART));
  opcode[0] = 0xcd;
  CHECK(!memcmp(&tf, &original, sizeof(tf)));
  tf.eax = 17;
  CHECK(!sigrestartframe(&p, &tf, SYS_write, P9_SA_RESTART) && tf.eax == 17);
  tf = original; tf.trapno = T_IRQ0;
  CHECK(!sigrestartframe(&p, &tf, SYS_read, P9_SA_RESTART));
  tf = original; tf.eip = 1;
  CHECK(!sigrestartframe(&p, &tf, SYS_read, P9_SA_RESTART));
  tf = original;
  CHECK(sigrestartframe(&p, &tf, SYS_waitpid, P9_SA_RESTART));
  CHECK(tf.eax == SYS_waitpid && tf.eip == 0x1000 && tf.esp == original.esp);
  CHECK(pledgeallows(PROM_STDIO, SYS_sigaction2, 0));
  CHECK(!pledgeallows(0, SYS_sigaction2, 0));
  puts("signal restart eligibility opcode validation partial results and pledge tests passed");
  return 0;
}
