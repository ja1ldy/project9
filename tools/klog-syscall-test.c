/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "types.h"
#include "defs.h"
#include "param.h"
#include "mmu.h"
#include "proc.h"
#include "p9abi.h"
#include "klog.h"

extern int puts(const char *);
extern void abort(void) __attribute__((noreturn));
extern int sys_klogread(void);
#define CHECK(x) do { if(!(x)){puts("kernel log syscall test failed at " #x);abort();} } while(0)

static struct proc p;
static int size = KLOG_SIZE, badarg, badptr, snapshots;
struct proc *myproc(void){return &p;}
int argint(int n, int *out){CHECK(n == 1); *out = size; return badarg ? -1 : 0;}
int argptrwrite(int n, char **out, int len){CHECK(n == 0 && len == KLOG_SIZE); *out = (char*)0x1000; return badptr ? -1 : 0;}
int klogsnapshot(pde_t *pgdir, uint addr){CHECK(pgdir == p.pgdir && addr == 0x1000); snapshots++; return 123;}

int
main(void)
{
  p.uid = 1000;
  CHECK(sys_klogread() == -P9_EPERM && !snapshots);
  p.uid = 0;
  badarg = 1; CHECK(sys_klogread() == -P9_EFAULT && !snapshots);
  badarg = 0; size = -1; CHECK(sys_klogread() == -P9_EINVAL && !snapshots);
  size = KLOG_SIZE-1; CHECK(sys_klogread() == -P9_EINVAL && !snapshots);
  size = KLOG_SIZE; badptr = 1; CHECK(sys_klogread() == -P9_EFAULT && !snapshots);
  badptr = 0; CHECK(sys_klogread() == 123 && snapshots == 1);
  puts("kernel log root permission size pointer and snapshot dispatch tests passed");
  return 0;
}
