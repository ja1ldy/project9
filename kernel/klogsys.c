/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "types.h"
#include "defs.h"
#include "param.h"
#include "mmu.h"
#include "proc.h"
#include "p9abi.h"
#include "klog.h"

int
sys_klogread(void)
{
  char *out;
  int size;

  if(myproc()->uid != 0)
    return -P9_EPERM;
  if(argint(1, &size) < 0)
    return -P9_EFAULT;
  if(size != (int)KLOG_SIZE)
    return -P9_EINVAL;
  if(argptrwrite(0, &out, size) < 0)
    return -P9_EFAULT;
  return klogsnapshot(myproc()->pgdir, (uint)(uptr)out);
}
