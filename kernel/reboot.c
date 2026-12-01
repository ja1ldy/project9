/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include "types.h"
#include "defs.h"
#include "mmu.h"
#include "param.h"
#include "proc.h"
#include "p9abi.h"
#include "reboot.h"

int
sys_reboot(void)
{
  int how, result;

  if(myproc()->uid)
    return -P9_EPERM;
  if(argint(0, &how) < 0 || (how != RB_POWEROFF && how != RB_REBOOT))
    return -P9_EINVAL;
  result = fsfreeze();
  if(result < 0)
    return result;
  cprintf("Project9: filesystems synchronized\n");
  if(how == RB_POWEROFF)
    pcpoweroff();
  pcreset();
}
