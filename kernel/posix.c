/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include "types.h"
#include "defs.h"
#include "param.h"
#include "mmu.h"
#include "proc.h"
#include "spinlock.h"
#include "p9abi.h"

static uint readyseq;

void
selectnotify(void)
{
  acquire(&tickslock);
  readyseq++;
  wakeup(&readyseq);
  wakeup(&ticks);
  release(&tickslock);
}

static int
getset(int arg, fd_set **set, fd_set *wanted)
{
  int addr;

  memset(wanted, 0, sizeof(*wanted));
  if(argint(arg, &addr) < 0 || (addr &&
     argptrwrite(arg, (char**)set, sizeof(*wanted)) < 0))
    return -1;
  if(addr){
    if(copyin(myproc()->pgdir, wanted, (uint)(uptr)*set, sizeof(*wanted)) < 0)
      return -1;
  } else
    *set = 0;
  return 0;
}

int
sys_select(void)
{
  fd_set *rd = 0, *wr = 0, *ex = 0, readset, writeset, exceptset, r, w;
  struct proc *p = myproc();
  struct timeval *tv, timeout;
  uint start, now, seq, duration = 0, bit, word;
  int nfds, addr, fd, count;

  if(argint(0, &nfds) < 0 || nfds < 0 || nfds > FD_SETSIZE ||
     getset(1, &rd, &readset) < 0 || getset(2, &wr, &writeset) < 0 ||
     getset(3, &ex, &exceptset) < 0 || argint(4, &addr) < 0)
    return -P9_EINVAL;
  if(addr){
    if(argptr(4, (char**)&tv, sizeof(timeout)) < 0 ||
       copyin(p->pgdir, &timeout, (uint)(uptr)tv, sizeof(timeout)) < 0)
      return -P9_EFAULT;
    if(timeout.tv_sec < 0 || timeout.tv_usec < 0 || timeout.tv_usec >= 1000000 ||
       (uint)timeout.tv_sec > (0x7fffffffU - P9_HZ) / P9_HZ)
      return -P9_EINVAL;
    duration = (uint)timeout.tv_sec * P9_HZ +
               (timeout.tv_usec + 1000000/P9_HZ - 1) / (1000000/P9_HZ);
    if(duration)
      duration++;
  }
  for(fd = 0; fd < nfds; fd++)
    if(((readset.bits[fd/32] | writeset.bits[fd/32] | exceptset.bits[fd/32]) &
        (1U << (fd%32))) && (fd >= p->fdcap || !p->ofile[fd]))
      return -P9_EBADF;

  acquire(&tickslock);
  start = ticks;
  release(&tickslock);
  for(;;){
    acquire(&tickslock);
    now = ticks;
    seq = readyseq;
    release(&tickslock);
    memset(&r, 0, sizeof(r));
    memset(&w, 0, sizeof(w));
    count = 0;
    for(fd = 0; fd < nfds; fd++){
      word = fd / 32;
      bit = 1U << (fd % 32);
      if((readset.bits[word] & bit) && fileready(p->ofile[fd], 0)){
        r.bits[word] |= bit;
        count++;
      }
      if((writeset.bits[word] & bit) && fileready(p->ofile[fd], 1)){
        w.bits[word] |= bit;
        count++;
      }
    }
    if(count || (addr && now - start >= duration))
      break;

    // devices can change after the scan but before this wait starts
    acquire(&tickslock);
    if(readyseq == seq && (!addr || ticks == now) &&
       sleepintr(addr ? &ticks : &readyseq, &tickslock) < 0){
      release(&tickslock);
      return -P9_EINTR;
    }
    release(&tickslock);
  }
  memset(&exceptset, 0, sizeof(exceptset));
  if((rd && copyout(p->pgdir, (uint)(uptr)rd, &r, sizeof(r)) < 0) ||
     (wr && copyout(p->pgdir, (uint)(uptr)wr, &w, sizeof(w)) < 0) ||
     (ex && copyout(p->pgdir, (uint)(uptr)ex, &exceptset, sizeof(exceptset)) < 0))
    return -P9_EFAULT;
  return count;
}

int
sys_gettimeofday(void)
{
  struct timeval *tv = 0, now;
  struct timezone *tz = 0, zero = {0};
  struct proc *p = myproc();
  int addr, zone;

  if(argint(0, &addr) < 0 || argint(1, &zone) < 0 ||
     (addr && argptrwrite(0, (char**)&tv, sizeof(*tv)) < 0) ||
     (zone && argptrwrite(1, (char**)&tz, sizeof(*tz)) < 0))
    return -P9_EFAULT;
  if(addr){
    if(rtcgettime(&now) < 0)
      return -P9_EIO;
    if(copyout(p->pgdir, (uint)(uptr)tv, &now, sizeof(now)) < 0)
      return -P9_EFAULT;
  }
  if(zone && copyout(p->pgdir, (uint)(uptr)tz, &zero, sizeof(zero)) < 0)
    return -P9_EFAULT;
  return 0;
}

int
sys_clock_gettime(void)
{
  int id;
  struct timespec *out, now;
  if(argint(0, &id) < 0) return -P9_EINVAL;
  if(id != P9_CLOCK_REALTIME && id != P9_CLOCK_MONOTONIC) return -P9_EINVAL;
  if(argptrwrite(1, (char**)&out, sizeof(*out)) < 0 || !out) return -P9_EFAULT;
  if(id == P9_CLOCK_REALTIME){
    struct timeval tv;
    if(rtcgettime(&tv) < 0) return -P9_EIO;
    now.tv_sec = tv.tv_sec;
    now.tv_nsec = tv.tv_usec * 1000;
  } else {
    acquire(&tickslock);
    uint seconds = monotonic_seconds, fraction = monotonic_ticks;
    release(&tickslock);
    if(seconds > 0x7fffffffU) return -P9_EOVERFLOW;
    now.tv_sec = seconds;
    now.tv_nsec = fraction * (1000000000 / P9_HZ);
  }
  return copyout(myproc()->pgdir, (uint)(uptr)out, &now, sizeof(now)) < 0 ? -P9_EFAULT : 0;
}

int
sys_setsid(void)
{
  int sid = newsession();
  return sid < 0 ? -P9_EPERM : sid;
}

int
sys_sigmask(void)
{
  int mode, mask;
  if(argint(0, &mode) < 0 || argint(1, &mask) < 0 || mode < -1 || mode > 2)
    return -P9_EINVAL;
  return signalmask(mode, mask);
}

static int
sigaction_common(int extended)
{
  int sig, handler, tramp, mask, addr;
  uint *old = 0, previous;

  if(argint(0, &sig) < 0 || argint(1, &handler) < 0 ||
     argint(2, &tramp) < 0 || argint(3, &mask) < 0 || argint(4, &addr) < 0 ||
     (addr && argptrwrite(4, (char**)&old, sizeof(*old)) < 0))
    return -P9_EINVAL;
  int result = extended ? setsignal2(sig, handler, tramp, mask, old ? &previous : 0) :
                          setsignalx(sig, handler, tramp, mask, old ? &previous : 0);
  if(result >= 0 && old && copyout(myproc()->pgdir, (uint)(uptr)old, &previous, sizeof(previous)) < 0)
    return -P9_EFAULT;
  return result;
}

int
sys_sigactionx(void)
{
  return sigaction_common(0);
}

int
sys_sigaction2(void)
{
  return sigaction_common(1);
}

int
sys_poll(void)
{
  struct proc *p = myproc();
  struct pollfd small[8], *item = small;
  char *user = 0;
  int n, timeout, result;
  uint bytes;

  if(argint(1, &n) < 0 || n < 0 || n > FD_SETSIZE ||
     argint(2, &timeout) < 0 || (n && argptrwrite(0, &user, n * sizeof(*item)) < 0))
    return -P9_EINVAL;
  bytes = n * sizeof(*item);
  _Static_assert(FD_SETSIZE * sizeof(*item) <= PGSIZE, "poll snapshot exceeds a page");
  if(n > NELEM(small)){
    item = (struct pollfd*)kalloc();
    if(!item)
      return -P9_ENOMEM;
  }
  if(n && copyin(p->pgdir, item, (uint)(uptr)user, bytes) < 0){
    result = -P9_EFAULT;
    goto done;
  }
  uint duration = timeout > 0 ? ((uint)timeout + (1000 / P9_HZ) - 1) / (1000 / P9_HZ) + 1 : 0;
  acquire(&tickslock);
  uint start = ticks;
  release(&tickslock);
  for(;;){
    acquire(&tickslock);
    uint now = ticks, seq = readyseq;
    release(&tickslock);
    int ready = 0;
    for(int i = 0; i < n; i++){
      int fd = item[i].fd;
      item[i].revents = fd < 0 ? 0 : fd >= p->fdcap || !p->ofile[fd] ? POLLNVAL :
        filepoll(p->ofile[fd], item[i].events);
      ready += !!item[i].revents;
    }
    if(ready || (timeout >= 0 && now - start >= duration)){
      result = ready;
      if(n && copyout(p->pgdir, (uint)(uptr)user, item, bytes) < 0)
        result = -P9_EFAULT;
      break;
    }
    acquire(&tickslock);
    if(seq == readyseq && (timeout < 0 || now == ticks) &&
       sleepintr(timeout < 0 ? &readyseq : &ticks, &tickslock) < 0){
      release(&tickslock);
      result = -P9_EINTR;
      break;
    }
    release(&tickslock);
  }
done:
  if(item != small)
    kfree((char*)item);
  return result;
}

int
sys_pgroup(void)
{
  int op,pid,group;
  if(argint(0,&op)<0 || argint(1,&pid)<0 || argint(2,&group)<0) return -P9_EINVAL;
  return pgroup(op,pid,group);
}

int
sys_sigstate(void)
{
  int op,restore;
  struct p9_sigstate state;
  char *data;
  struct proc *p = myproc();

  if(argint(0,&op)<0 || argint(1,&restore)<0 || op<P9_SIGSTATE_GET || op>P9_SIGSTATE_PENDING ||
     (op==P9_SIGSTATE_RESTORE ? argptr(2,&data,sizeof(state)) : argptrwrite(2,&data,sizeof(state)))<0)
    return -P9_EINVAL;
  if(op == P9_SIGSTATE_RESTORE && copyin(p->pgdir, &state, (uint)(uptr)data, sizeof(state)) < 0)
    return -P9_EFAULT;
  int result = sigstate(op, restore, &state);
  if(!result && op != P9_SIGSTATE_RESTORE &&
     copyout(p->pgdir, (uint)(uptr)data, &state, sizeof(state)) < 0)
    return -P9_EFAULT;
  return result;
}

int
sys_rlimit(void)
{
  int resource, set;
  struct p9_rlimit r;
  char *data;
  struct proc *p = myproc();
  uint *soft, *hard, ceiling;
  if(argint(0, &resource) < 0 ||
     (resource != P9_RLIMIT_NOFILE && resource != P9_RLIMIT_NPROC) ||
     argint(1, &set) < 0 || (set != 0 && set != 1))
    return -P9_EINVAL;
  if((set ? argptr(2, &data, sizeof(r)) :
            argptrwrite(2, &data, sizeof(r))) < 0)
    return -P9_EFAULT;
  soft = resource == P9_RLIMIT_NOFILE ? &p->fdsoft : &p->procsoft;
  hard = resource == P9_RLIMIT_NOFILE ? &p->fdhard : &p->prochard;
  ceiling = resource == P9_RLIMIT_NOFILE ? NOFILE : NPROC;
  if(!set){
    r.cur = *soft;
    r.max = *hard;
    return copyout(p->pgdir, (uint)(uptr)data, &r, sizeof(r)) < 0 ? -P9_EFAULT : 0;
  }
  if(copyin(p->pgdir, &r, (uint)(uptr)data, sizeof(r)) < 0)
    return -P9_EFAULT;
  uint cur = r.cur, max = r.max;
  if(cur > max || max > ceiling)
    return -P9_EINVAL;
  if(max > *hard && p->uid != 0)
    return -P9_EPERM;
  *soft = cur;
  *hard = max;
  return 0;
}
