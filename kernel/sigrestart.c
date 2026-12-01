/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include "types.h"
#include "defs.h"
#include "param.h"
#include "mmu.h"
#include "proc.h"
#include "p9abi.h"
#include "syscall.h"
#include "traps.h"

int
sigrestartable(int num, int pipe)
{
  return num == SYS_waitpid || (pipe && (num == SYS_read || num == SYS_write));
}

int
sigrestartframe(struct proc *p, struct trapframe *tf, int num, uint flags)
{
  uchar instruction[2];

  if(!sigrestartable(num, 1) || !(flags & P9_SA_RESTART) ||
     p->suspend_active || p->insignal || tf->trapno != T_SYSCALL ||
     (tf->cs & 3) != DPL_USER || tf->eax != (uint)-P9_EINTR ||
     tf->eip < sizeof(instruction) ||
     copyin(p->pgdir, instruction, tf->eip - sizeof(instruction), sizeof(instruction)) < 0 ||
     instruction[0] != 0xcd || instruction[1] != T_SYSCALL)
    return 0;
  /* reenter the dispatcher so changed descriptors and policy are checked again */
  tf->eax = num;
  tf->eip -= sizeof(instruction);
  return 1;
}
