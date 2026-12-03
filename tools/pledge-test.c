/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "types.h"
#include "defs.h"
#include "param.h"
#include "mmu.h"
#include "proc.h"
#include "syscall.h"
#include "pledge.h"
#include "p9abi.h"
#include "fcntl.h"
#include "ioctl.h"
#include "random.h"
#include "local.h"
#include "ip4kern.h"

extern int puts(const char *);
extern void abort(void) __attribute__((noreturn));
#define CHECK(x) do { if(!(x)){puts("pledge test failed at " #x);abort();} } while(0)

int
main(void)
{
  static struct proc p;
  uint mask = 123;
  CHECK(pledgeparse("  stdio\trpath stdio  ", &mask) == 0 && mask == (PROM_STDIO | PROM_RPATH));
  CHECK(pledgeparse("stdioX", &mask) == -P9_EINVAL && mask == (PROM_STDIO | PROM_RPATH));
  CHECK(pledgeparse("inet unix", &mask) == 0 && mask == (PROM_INET | PROM_UNIX));
  CHECK(pledgeparse("dns", &mask) == -P9_EINVAL);
  CHECK(pledgeparse("", &mask) == 0 && !mask);
  CHECK(pledgeset(&p, 0, 0) == 0 && !p.pledged);
  CHECK(pledgeset(&p, 0, "stdio") == -P9_EINVAL && !p.pledged);
  CHECK(pledgeset(&p, "stdio", "exec") == -P9_EPERM && !p.pledged);
  CHECK(pledgeset(&p, "stdio rpath exec proc", "stdio rpath") == 0);
  CHECK(p.pledged && p.promises == (PROM_STDIO | PROM_RPATH | PROM_EXEC | PROM_PROC));
  CHECK(p.execpromises == (PROM_STDIO | PROM_RPATH));
  CHECK(pledgeset(&p, "stdio exec", "stdio exec") == -P9_EPERM);
  CHECK(p.promises == (PROM_STDIO | PROM_RPATH | PROM_EXEC | PROM_PROC));
  CHECK(pledgeset(&p, "stdio rpath exec", "stdio") == 0 && p.execpromises == PROM_STDIO);
  CHECK(pledgeset(&p, "stdio rpath exec proc", 0) == -P9_EPERM);
  CHECK(pledgeset(&p, 0, "stdio rpath") == -P9_EPERM);
  CHECK(pledgeset(&p, "stdio", "bad") == -P9_EINVAL && (p.promises & PROM_EXEC));
  CHECK(pledgeset(&p, "stdio", 0) == 0 && p.promises == PROM_STDIO && p.execpromises == PROM_STDIO);
  CHECK(pledgeset(&p, "", 0) == 0 && p.pledged && !p.promises && !p.execpromises);
  CHECK(pledgeset(&p, "stdio", 0) == -P9_EPERM);
  CHECK(pledgeallows(0, SYS_exitstatus, 0) && pledgeallows(0, SYS_sigreturn, 0));
  CHECK(!pledgeallows(0, SYS_read, 0));
  CHECK(pledgeallows(PROM_STDIO, SYS_read, 0));
  CHECK(pledgeallows(PROM_STDIO, SYS_send_signal, 1));
  CHECK(!pledgeallows(PROM_STDIO, SYS_send_signal, 0));
  CHECK(!pledgeallows(PROM_STDIO, SYS_fork, 0));
  CHECK(pledgeallows(PROM_PROC, SYS_fork, 0));
  CHECK(!pledgeallows(PROM_PROC, SYS_forkjob, 0));
  CHECK(pledgeallows(PROM_PROC | PROM_TTY, SYS_forkjob, 0));
  CHECK(pledgeallows(PROM_RPATH, SYS_open, O_RDONLY));
  CHECK(!pledgeallows(PROM_RPATH, SYS_open, O_WRONLY));
  CHECK(!pledgeallows(PROM_RPATH, SYS_open, O_RDONLY | O_CREATE));
  CHECK(!pledgeallows(PROM_WPATH, SYS_open, O_WRONLY | O_CREATE));
  CHECK(!pledgeallows(PROM_CPATH, SYS_open, O_WRONLY | O_CREATE));
  CHECK(pledgeallows(PROM_WPATH | PROM_CPATH, SYS_open, O_WRONLY | O_CREATE));
  CHECK(!pledgeallows(PROM_WPATH, SYS_open, O_RDWR));
  CHECK(pledgeallows(PROM_RPATH | PROM_WPATH, SYS_open, O_RDWR | O_TRUNC));
  CHECK(pledgeallows(PROM_STDIO, SYS_mmap, MAP_PRIVATE | MAP_ANONYMOUS));
  CHECK(!pledgeallows(PROM_ALL, SYS_mmap, MAP_SHARED));
  CHECK(pledgeallows(PROM_STDIO, SYS_randomctl, RANDOM_GET));
  CHECK(!pledgeallows(PROM_ALL, SYS_randomctl, RANDOM_SEED));
  CHECK(!pledgeallows(PROM_ALL, SYS_randomctl, RANDOM_FRESH_SEED));
  CHECK(!pledgeallows(PROM_ALL, SYS_randomctl, RANDOM_HARDWARE));
  CHECK(pledgeallows(PROM_STDIO, SYS_rlimit, 0));
  CHECK(!pledgeallows(PROM_STDIO, SYS_rlimit, 1));
  CHECK(pledgeallows(PROM_STDIO, SYS_ioctl, FIONREAD));
  CHECK(!pledgeallows(PROM_STDIO, SYS_ioctl, TIOCSETA));
  CHECK(pledgeallows(PROM_TTY, SYS_ioctl, TIOCSETA));
  CHECK(!pledgeallows(PROM_ALL, SYS_ioctl, 0x1234));
  CHECK(!pledgeallows(PROM_ALL, SYS_doas, 0));
  CHECK(!pledgeallows(PROM_ALL, SYS_account, 0));
  CHECK(!pledgeallows(PROM_ALL, SYS_diskctl, 0));
  CHECK(!pledgeallows(PROM_ALL, SYS_installmount, 0));
  CHECK(!pledgeallows(PROM_ALL, SYS_reboot, 0));
  CHECK(!pledgeallows(PROM_ALL, SYS_socket, 0));
  CHECK(pledgeallows(PROM_INET, SYS_socket, AF_INET));
  CHECK(!pledgeallows(PROM_INET, SYS_socket, AF_UNIX));
  CHECK(pledgeallows(PROM_UNIX, SYS_socket, AF_UNIX));
  CHECK(!pledgeallows(PROM_UNIX, SYS_socket, AF_INET));
  CHECK(pledgeallows(PROM_INET, SYS_ip4config, IP4_GET));
  CHECK(pledgeallows(PROM_INET, SYS_ip4config, IP4_GET_EM));
  CHECK(pledgeallows(PROM_INET, SYS_ip4config, IP4_GET_RE));
  CHECK(!pledgeallows(PROM_UNIX, SYS_ip4config, IP4_GET_EM));
  CHECK(!pledgeallows(PROM_STDIO, SYS_ip4config, IP4_GET_RE));
  CHECK(!pledgeallows(PROM_ALL, SYS_ip4config, IP4_SET));
  CHECK(!pledgeallows(PROM_UNIX, SYS_ip4config, IP4_GET));
  CHECK(!pledgeallows(PROM_ALL, SYS_ip4echo, 0));
  CHECK(!pledgeallows(PROM_ALL, SYS_ip4trace, 0));
  int netcalls[] = {SYS_bind, SYS_connect, SYS_listen, SYS_accept,
    SYS_shutdown, SYS_sendto, SYS_recvfrom, SYS_setsockopt,
    SYS_getsockname, SYS_getpeername, SYS_getsockopt};
  for(uint i = 0; i < NELEM(netcalls); i++){
    int num = netcalls[i];
    CHECK(!pledgeallows(PROM_STDIO, num, 0));
    CHECK(pledgeallows(PROM_INET, num, 0));
    CHECK(pledgeallows(PROM_UNIX, num, 0));
    CHECK(pledgenetallows(PROM_INET, num, AF_INET));
    CHECK(!pledgenetallows(PROM_INET | PROM_RPATH | PROM_CPATH, num, AF_UNIX));
    CHECK(!pledgenetallows(PROM_UNIX, num, AF_INET));
    CHECK(pledgenetallows(PROM_UNIX | PROM_RPATH | PROM_CPATH, num, AF_UNIX));
    CHECK(!pledgenetallows(PROM_ALL, num, 0));
  }
  CHECK(!pledgenetallows(PROM_UNIX, SYS_bind, AF_UNIX));
  CHECK(!pledgenetallows(PROM_UNIX, SYS_connect, AF_UNIX));
  CHECK(!pledgenetallows(PROM_UNIX | PROM_RPATH, SYS_bind, AF_UNIX));
  CHECK(!pledgenetallows(PROM_UNIX | PROM_CPATH, SYS_connect, AF_UNIX));
  CHECK(!pledgenetallows(PROM_ALL, SYS_reboot, AF_INET));
  CHECK(pledgeset(&p, "inet", 0) == -P9_EPERM);
  CHECK(!pledgeallows(PROM_ALL, SYS_mknod, 0));
  CHECK(pledgeallows(PROM_RPATH, SYS_unveil, 0));
  CHECK(!pledgeallows(PROM_STDIO, SYS_unveil, 0));
  CHECK(!pledgeallows(PROM_ALL, SYS_klogread, 0));
  CHECK(!pledgeallows(PROM_ALL, SYS_pfctl, 0));
  CHECK(!pledgeallows(PROM_ALL, SYS_pfctl + 1, 0));
  puts("pledge parser monotonic policy argument gates and default denial tests passed");
  return 0;
}
