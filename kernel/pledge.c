/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "types.h"
#include "defs.h"
#include "param.h"
#include "mmu.h"
#include "proc.h"
#include "syscall.h"
#include "p9abi.h"
#include "pledge.h"
#include "fcntl.h"
#include "ioctl.h"
#include "random.h"
#include "local.h"
#include "ip4kern.h"

static const struct {
  const char *name;
  uint mask;
} words[] = {
  {"stdio", PROM_STDIO}, {"rpath", PROM_RPATH}, {"wpath", PROM_WPATH},
  {"cpath", PROM_CPATH}, {"proc", PROM_PROC}, {"exec", PROM_EXEC},
  {"id", PROM_ID}, {"tty", PROM_TTY},
  {"inet", PROM_INET}, {"unix", PROM_UNIX},
};

int
pledgeparse(const char *s, uint *mask)
{
  uint result = 0, len, i, j;

  while(*s){
    if(*s == ' ' || *s == '\t'){
      s++;
      continue;
    }
    for(len = 0; s[len] && s[len] != ' ' && s[len] != '\t'; len++)
      if(len >= PLEDGE_MAX - 1)
        return -P9_EINVAL;
    for(i = 0; i < NELEM(words); i++){
      for(j = 0; j < len && words[i].name[j] == s[j]; j++)
        ;
      if(j == len && !words[i].name[j])
        break;
    }
    if(i == NELEM(words))
      return -P9_EINVAL;
    result |= words[i].mask;
    s += len;
  }
  *mask = result;
  return 0;
}

int
pledgeset(struct proc *p, const char *current, const char *future)
{
  uint old = p->pledged ? p->promises : PROM_ALL;
  uint next = old, exec = p->pledged ? p->execpromises : PROM_ALL;

  if(!current && !future)
    return 0;
  if(!current && !p->pledged)
    return -P9_EINVAL;
  if(current && pledgeparse(current, &next) < 0)
    return -P9_EINVAL;
  if(next & ~old)
    return -P9_EPERM;
  if(future){
    uint requested;
    if(pledgeparse(future, &requested) < 0)
      return -P9_EINVAL;
    if(requested & ~(exec & next))
      return -P9_EPERM;
    exec = requested;
  }
  p->pledged = 1;
  p->promises = next;
  p->execpromises = exec & next;
  return 0;
}

/* the actual socket family is checked again by the socket syscall */
int
pledgenetallows(uint mask, int num, int domain)
{
  uint need;

  if(domain == AF_INET)
    need = PROM_INET;
  else if(domain == AF_UNIX)
    need = PROM_UNIX;
  else
    return 0;
  switch(num){
  case SYS_bind:
    if(domain == AF_UNIX)
      need |= PROM_CPATH;
    break;
  case SYS_connect:
    if(domain == AF_UNIX)
      need |= PROM_RPATH;
    break;
  case SYS_socket: case SYS_listen: case SYS_accept: case SYS_shutdown:
  case SYS_sendto: case SYS_recvfrom: case SYS_setsockopt:
  case SYS_getsockname: case SYS_getpeername: case SYS_getsockopt:
    break;
  default:
    return 0;
  }
  return (mask & need) == need;
}

/* unknown and privileged calls have no promise by default */
int
pledgeallows(uint mask, int num, int arg)
{
  uint need;

  switch(num){
  case SYS_pledge: case SYS_exit: case SYS_exitstatus: case SYS_sigreturn:
    return 1;
  case SYS_read: case SYS_write: case SYS_pread: case SYS_pwrite:
  case SYS_close: case SYS_dup: case SYS_dup2: case SYS_fcntl:
  case SYS_pipe: case SYS_lseek: case SYS_fstat: case SYS_fstatx:
  case SYS_fstatx2: case SYS_fstatvfs: case SYS_getdent:
  case SYS_sbrk: case SYS_munmap: case SYS_select: case SYS_poll:
  case SYS_sleep: case SYS_uptime: case SYS_gettimeofday: case SYS_clock_gettime:
  case SYS_getpid: case SYS_getppid: case SYS_getuid: case SYS_getgid:
  case SYS_geteuid: case SYS_getegid: case SYS_getruid: case SYS_getrgid:
  case SYS_getresuid: case SYS_getresgid: case SYS_getgroups:
  case SYS_sigaction: case SYS_sigactionx: case SYS_sigaction2:
  case SYS_sigmask: case SYS_sigstate:
  case SYS_sigsuspend: case SYS_alarm: case SYS_rusage: case SYS_umask:
    need = PROM_STDIO;
    break;
  case SYS_socket:
    return pledgenetallows(mask, num, arg);
  case SYS_bind: case SYS_connect: case SYS_listen: case SYS_accept:
  case SYS_shutdown: case SYS_sendto: case SYS_recvfrom: case SYS_setsockopt:
  case SYS_getsockname: case SYS_getpeername: case SYS_getsockopt:
    return !!(mask & (PROM_INET | PROM_UNIX));
  case SYS_ip4config:
    return (arg == IP4_GET || arg == IP4_GET_EM || arg == IP4_GET_RE) && !!(mask & PROM_INET);
  case SYS_mmap:
    if(arg != MAP_PRIVATE && arg != (MAP_PRIVATE | MAP_ANONYMOUS))
      return 0;
    need = PROM_STDIO;
    break;
  case SYS_randomctl:
    if(arg != RANDOM_GET && arg != RANDOM_STATUS)
      return 0;
    need = PROM_STDIO;
    break;
  case SYS_rlimit:
    need = arg == 0 ? PROM_STDIO : PROM_PROC;
    break;
  case SYS_open:
    need = (arg & 3) == O_WRONLY ? PROM_WPATH :
           (arg & 3) == O_RDWR ? PROM_RPATH | PROM_WPATH : PROM_RPATH;
    if(arg & (O_TRUNC | O_APPEND)) need |= PROM_WPATH;
    if(arg & O_CREATE) need |= PROM_CPATH;
    break;
  case SYS_unveil:
    need = PROM_RPATH;
    break;
  case SYS_statx: case SYS_lstatx: case SYS_statx2: case SYS_lstatx2:
  case SYS_access: case SYS_readlink: case SYS_chdir: case SYS_getcwd:
  case SYS_statvfs: case SYS_filemtime:
    need = PROM_RPATH;
    break;
  case SYS_chmod: case SYS_fchmod: case SYS_filetruncate:
    need = PROM_WPATH;
    break;
  case SYS_mkdir: case SYS_unlink: case SYS_unlinkdir: case SYS_symlink:
  case SYS_rename:
    need = PROM_CPATH;
    break;
  case SYS_link:
    need = PROM_RPATH | PROM_CPATH;
    break;
  case SYS_kill: case SYS_send_signal:
    return !!(mask & PROM_PROC) || (arg && !!(mask & PROM_STDIO));
  case SYS_fork: case SYS_wait: case SYS_waitpid:
  case SYS_pgroup: case SYS_setsid:
    need = PROM_PROC;
    break;
  case SYS_forkjob: case SYS_jobctl: case SYS_jobctlx:
    need = PROM_PROC | PROM_TTY;
    break;
  case SYS_exec: case SYS_execve:
    need = PROM_EXEC;
    break;
  case SYS_setuid: case SYS_setgid: case SYS_setid: case SYS_setgroups:
  case SYS_setresuid: case SYS_setresgid:
    need = PROM_ID;
    break;
  case SYS_chown:
    need = PROM_ID | PROM_WPATH;
    break;
  case SYS_ttyctl: case SYS_setecho:
    need = PROM_TTY;
    break;
  case SYS_ioctl:
    switch(arg){
    case FIONREAD: need = PROM_STDIO; break;
    case TIOCGETA: case TIOCSETA: case TIOCSETAW: case TIOCSETAF:
    case TIOCGWINSZ: case TIOCSWINSZ: case TIOCGPTY: case TIOCGPGRP:
    case TIOCSPGRP: case TIOCSCTTY:
      need = PROM_TTY;
      break;
    default: return 0;
    }
    break;
  default:
    return 0;
  }
  return (mask & need) == need;
}
