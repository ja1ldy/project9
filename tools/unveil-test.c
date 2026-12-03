/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "types.h"
#include "defs.h"
#include "param.h"
#include "mmu.h"
#include "proc.h"
#include "stat.h"
#include "fs.h"
#include "mode.h"
#include "spinlock.h"
#include "sleeplock.h"
#include "file.h"
#include "syscall.h"
#include "p9abi.h"
#include "fcntl.h"
#include "random.h"

extern int puts(const char *);
extern void abort(void) __attribute__((noreturn));
#define CHECK(x) do { if(!(x)){ puts("unveil failed at " #x); abort(); } } while(0)

static int transaction;

struct inode *idup(struct inode *ip) { ip->ref++; return ip; }
void iput(struct inode *ip) { CHECK(transaction && ip->ref > 1); ip->ref--; }
void begin_op(void) { CHECK(!transaction); transaction = 1; }
void end_op(void) { CHECK(transaction); transaction = 0; }
int inodeaccess(struct inode *ip, int mask) { return (ip->mode & mask) == (uint)mask; }

int
main(void)
{
  static struct proc p, child;
  static struct inode files[UNVEIL_MAX + 1], dir, alias;

  for(int i = 0; i < UNVEIL_MAX + 1; i++){
    files[i].type = T_FILE;
    files[i].ref = 1;
    files[i].mode = M_READ | M_EXEC;
  }
  dir.type = T_DIR;
  CHECK(unveilperm(&p, &dir, M_READ));
  CHECK(unveiladd(&p, &dir, M_READ) == -P9_EINVAL && !p.unveiled);
  CHECK(unveiladd(&p, &files[0], M_WRITE) == -P9_EINVAL && !p.unveiled);
  files[0].mode = M_READ;
  CHECK(unveiladd(&p, &files[0], M_EXEC) == -P9_EACCES && !p.unveiled);
  files[0].mode |= M_EXEC;
  CHECK(unveiladd(&p, &files[0], M_READ | M_EXEC) == 0 && p.unveiled);
  CHECK(files[0].ref == 2 && unveilperm(&p, &files[0], M_READ | M_EXEC));
  CHECK(!unveilperm(&p, &files[1], M_READ));
  alias = files[0];
  CHECK(!unveilperm(&p, &alias, M_READ));
  CHECK(unveiladd(&p, &files[0], M_READ) == 0);
  CHECK(!unveilperm(&p, &files[0], M_EXEC));
  CHECK(unveiladd(&p, &files[0], M_READ | M_EXEC) == -P9_EPERM);
  for(int i = 1; i < UNVEIL_MAX; i++)
    CHECK(unveiladd(&p, &files[i], M_READ) == 0);
  CHECK(unveiladd(&p, &files[UNVEIL_MAX], M_READ) == -P9_ENOSPC);
  unveilclone(&child, &p);
  CHECK(child.unveiled && child.unveillocked && files[0].ref == 3);
  CHECK(unveiladd(&child, &files[0], 0) == -P9_EPERM);
  CHECK(unveiladd(&p, &files[0], 0) == 0 && !unveilperm(&p, &files[0], 0));
  CHECK(unveilperm(&child, &files[0], M_READ));
  p.unveillocked = 1;
  CHECK(unveiladd(&p, &files[0], M_READ) == -P9_EPERM);
  CHECK(unveilallows(SYS_open, O_RDONLY | O_CLOEXEC));
  CHECK(!unveilallows(SYS_open, O_WRONLY) && !unveilallows(SYS_open, O_CREATE));
  CHECK(!unveilallows(SYS_open, O_TRUNC) && !unveilallows(SYS_open, O_APPEND));
  CHECK(unveilallows(SYS_access, M_READ | M_EXEC) && !unveilallows(SYS_access, M_WRITE));
  CHECK(unveilallows(SYS_execve, 0) && unveilallows(SYS_statx, 0));
  CHECK(unveilallows(SYS_read, 0) && unveilallows(SYS_write, 0));
  CHECK(!unveilallows(SYS_chdir, 0) && !unveilallows(SYS_unlink, 0));
  CHECK(!unveilallows(SYS_rename, 0) && !unveilallows(SYS_symlink, 0));
  CHECK(!unveilallows(SYS_link, 0) && !unveilallows(SYS_doas, 0));
  CHECK(!unveilallows(SYS_socket, 0) && !unveilallows(SYS_ioctl, 0));
  CHECK(!unveilallows(SYS_randomctl, RANDOM_SEED) && !unveilallows(SYS_diskctl, 0));
  CHECK(!unveilallows(SYS_randomctl, RANDOM_FRESH_SEED));
  CHECK(!unveilallows(SYS_randomctl, RANDOM_HARDWARE));
  CHECK(!unveilallows(SYS_getprocargv, 0) && !unveilallows(9999, 0));
  CHECK(!unveilallows(SYS_klogread, 0));
  CHECK(!unveilallows(SYS_pfctl, 0));
  unveilfree(&child);
  unveilfree(&p);
  for(int i = 0; i < UNVEIL_MAX + 1; i++)
    CHECK(files[i].ref == 1);
  CHECK(!transaction);
  puts("unveil object rules reduction locked inheritance syscall gates and reference lifetime tests passed");
  return 0;
}
