/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include "types.h"
#include "ext2.h"
#include "kassert.h"
#include "procinfo.h"
#include "defs.h"
#include "param.h"
#include "memlayout.h"
#include "mmu.h"
#include "x86.h"
#include "proc.h"
#include "p9abi.h"
#include "tty.h"
#include "wait.h"
#include "usbhost.h"
#include "spinlock.h"
#include "sleeplock.h"
#include "file.h"

struct {
  struct spinlock lock;
  struct proc *proc[NPROC];
} ptable;

static struct proc *initproc;
static int ttyfg;

static uint nextpid = 1;
extern void forkret(void);
extern void trapret(void);

/* keep the slot cursor independent of the lifetime of the current process */
#define EACH_PROC(p) for(int slot_##p = 0; ((p) = procslotnext(ptable.proc, &slot_##p)) != 0; )

static void wakeup1(void *chan);
static void sendsignal(struct proc*, int);

static int *
foreground_slot(struct proc *p)
{
  return p->ctty ? ptyforeground(p->ctty->pty) : &ttyfg;
}

static void
dropctty(void)
{
  struct proc *p = myproc();
  acquire(&ptable.lock);
  struct file *f = p->ctty;
  p->ctty = 0;
  p->tty_cbreak = 0;
  release(&ptable.lock);
  if(f)
    fileclose(f);
}
static int interrupted(struct proc*);
static int nextsignal(struct proc*);
static void child_event(struct proc*);
static void stop_current(struct proc*, int);

#define STOP_MASK ((1U << SIGSTOP) | (1U << SIGTSTP) | (1U << SIGTTIN) | (1U << SIGTTOU))

void
pinit(void)
{
  initlock(&ptable.lock, "ptable");
}

// must be called with interrupts disabled
int
cpuid() {
  return mycpu()-cpus;
}

// disable interrupts before calling so the lookup stays on this cpu
struct cpu*
mycpu(void)
{
  int apicid, i;
  
  if(readeflags()&FL_IF)
    panic("mycpu called with interrupts enabled\n");
  
  apicid = lapicid();
  // apic ids can have gaps so look for the matching cpu entry
  for (i = 0; i < ncpu; ++i) {
    if (cpus[i].apicid == apicid)
      return &cpus[i];
  }
  panic("unknown apicid\n");
}

// keep the caller on this cpu while reading its current process
struct proc*
myproc(void) {
  struct cpu *c;
  struct proc *p;
  pushcli();
  c = mycpu();
  p = c->proc;
  popcli();
  return p;
}

// a recycled pid must not name a live process group or session
static int
allocatepid(void)
{
  for(;;){
    struct proc *p;
    int candidate = nextpid++;
    if(nextpid > 0x7fffffffU)
      nextpid = 2;
    EACH_PROC(p)
      if(p->state != UNUSED && (p->pid == candidate ||
         p->pgid == candidate || p->sid == candidate))
        break;
    if(!p)
      return candidate;
  }
}

void
setprocimage(const char *name, char **argv)
{
  struct proc *p = myproc();
  int len = 0;
  acquire(&ptable.lock);
  p->suid = p->uid;
  p->sgid = p->gid;
  p->credchanged = !creduniform(p);
  safestrcpy(p->name, name, sizeof p->name);
  memset(p->argvdata, 0, PROCARGV_MAX);
  for(int i = 0; argv[i]; i++){
    int n = strlen(argv[i]) + 1;
    if(n > PROCARGV_MAX - len){
      len = 0;
      memset(p->argvdata, 0, PROCARGV_MAX);
      break;
    }
    memmove(p->argvdata + len, argv[i], n);
    len += n;
  }
  p->argvlen = len;
  release(&ptable.lock);
}

int
procargvsnapshot(int pid, char *out, int size)
{
  struct proc *p, *self = myproc();
  int result = -P9_ESRCH;
  acquire(&ptable.lock);
  EACH_PROC(p){
    if(p->pid != pid || p->state == UNUSED || p->state == EMBRYO || p->state == ZOMBIE)
      continue;
    if(p != self && (p->uid != self->uid || p->ruid != self->ruid ||
       p->suid != self->suid || p->gid != self->gid || p->rgid != self->rgid ||
       p->sgid != self->sgid || p->credchanged || !creduniform(p) ||
       !creduniform(self) || p->ngroups != self->ngroups ||
       memcmp(p->groups, self->groups, sizeof(p->groups))))
      result = -P9_EACCES;
    else if(!p->argvlen)
      result = -P9_ENOENT;
    else if(size < p->argvlen)
      result = -P9_ERANGE;
    else {
      result = p->argvlen;
      memmove(out, p->argvdata, result);
    }
    break;
  }
  release(&ptable.lock);
  return result;
}

//PAGEBREAK: 32
// reserve a process slot and prepare its kernel stack
// return 0 when no slot or stack is available
static struct proc*
allocproc(void)
{
  struct proc *p;
  char *sp;
  struct context *context;

  acquire(&ptable.lock);
  p = procreserve(ptable.proc, myproc());
  if(!p){
    release(&ptable.lock);
    return 0;
  }
  p->pid = allocatepid();
  fdinit(p);
  release(&ptable.lock);

  if((p->kstack = kstackalloc(p->slot)) == 0){
    acquire(&ptable.lock);
    procslotfree(ptable.proc, p);
    release(&ptable.lock);
    return 0;
  }
  kguardseed(p);
  memset(kstackptr(p, (uptr)p->kstack, KSTACKSIZE), 0, KSTACKSIZE);
  sp = p->kstack + KSTACKSIZE;

  // leave room for trap frame
  sp -= sizeof *p->tf;
  p->tf = (struct trapframe*)sp;

  // set up new context to start executing at forkret
  // which returns to trapret
  sp -= sizeof(uptr);
  *(uptr*)kstackptr(p, (uptr)sp, sizeof(uptr)) = (uptr)trapret;

  sp -= sizeof *p->context;
  p->context = (struct context*)sp;
  context = kstackptr(p, (uptr)p->context, sizeof *context);
  context->eip = (uptr)forkret;

  return p;
}

//PAGEBREAK: 32
// set up first user process
void
userinit(void)
{
  struct proc *p;
  struct trapframe *tf;
  extern char _binary_initcode_start[], _binary_initcode_size[];

  p = allocproc();
  KASSERT(p != 0);
  
  initproc = p;
  ttyfg = p->sid = p->pgid = p->pid;
  p->uid = p->gid = p->ruid = p->rgid = p->suid = p->sgid = 0;
  p->umask = 0022;
  if((p->pgdir = setupkvm()) == 0)
    panic("userinit: out of memory?");
  inituvm(p->pgdir, _binary_initcode_start, (uptr)_binary_initcode_size);
  p->heapbase = p->sz = PGSIZE;
  tf = kstackptr(p, (uptr)p->tf, sizeof *tf);
  memset(tf, 0, sizeof *tf);
  tf->cs = (SEG_UCODE << 3) | DPL_USER;
  tf->ds = (SEG_UDATA << 3) | DPL_USER;
  tf->es = tf->ds;
  tf->ss = tf->ds;
  tf->eflags = FL_IF;
  tf->esp = PGSIZE;
  tf->eip = 0;  // beginning of initcode.S

  safestrcpy(p->name, "initcode", sizeof(p->name));

  // publish the process under the table lock after its setup is complete
  acquire(&ptable.lock);

  p->state = RUNNABLE;

  release(&ptable.lock);
}

// Grow current process's memory by n bytes.
// Return 0 on success, -1 on failure.
int
growproc(int n)
{
  uint sz;
  struct proc *curproc = myproc();

  sz = curproc->sz;
  KASSERT(sz >= curproc->heapbase && sz < FILEMAP_BASE);
  if(n > 0){
    if((uint)n >= FILEMAP_BASE - sz)
      return -1;
    if((sz = allocuvm(curproc->pgdir, sz, sz + n)) == 0){
      switchuvm(curproc);
      return -1;
    }
  } else if(n < 0){
    if(0U - (uint)n > sz - curproc->heapbase)
      return -1;
    sz = deallocuvm(curproc->pgdir, sz, sz + n);
  }
  curproc->sz = sz;
  switchuvm(curproc);
  return 0;
}

// copy the caller into a child and make it runnable
// an ordinary fork keeps the parents group a new job usually gets its own
int
forkin(int job)
{
  int i, pid;
  struct proc *np;
  struct proc *curproc = myproc();

  // allocate process
  if((np = allocproc()) == 0){
    return -1;
  }

  // copy process state from proc
  np->pgdir = 0;
  if(fdensure(np, curproc->fdcap - 1) == 0)
    np->pgdir = copyuvm(curproc->pgdir, curproc->sz);
  if(!np->pgdir || private_clone(np, curproc) < 0 || (curproc->fbmaplen &&
     fbmapuser(np->pgdir, curproc->fbmaplen, curproc->fbmapwrite) < 0)){
    if(np->pgdir){
      freevm(np->pgdir);
      np->pgdir = 0;
    }
    fdfree(np);
    kstackfree(np);
    acquire(&ptable.lock);
    procslotfree(ptable.proc, np);
    release(&ptable.lock);
    return -1;
  }
  np->fbmaplen = curproc->fbmaplen;
  np->fbmapwrite = curproc->fbmapwrite;
  if(np->fbmapwrite)
    fbgraphics(1);
  unveilclone(np, curproc);
  np->pledged = curproc->pledged;
  np->promises = curproc->promises;
  np->execpromises = curproc->execpromises;
  np->sigmask = curproc->sigmask;
  fpusave(np->fpstate);
  np->fpvalid = 1;
  np->sz = curproc->sz;
  np->heapbase = curproc->heapbase;
  np->ngroups = curproc->ngroups;
  memmove(np->groups, curproc->groups, sizeof(np->groups));
  np->umask = curproc->umask;
  np->console_session = job == JOB_SESSION ? np->pid : curproc->console_session;
  if(job < 0){
    memmove(np->handlers, curproc->handlers, sizeof(np->handlers));
    memmove(np->handlermask, curproc->handlermask, sizeof(np->handlermask));
    np->sigoldmask = curproc->sigoldmask;
    memmove(np->fpsignal, curproc->fpsignal, sizeof(np->fpsignal));
    np->sigtramp = curproc->sigtramp;
    np->insignal = curproc->insignal;
    np->sigframe = curproc->sigframe;
  }
  struct trapframe *childtf = kstackptr(np, (uptr)np->tf, sizeof *childtf);
  *childtf = *curproc->tf;
  childtf->eax = 0;

  for(i = 0; i < curproc->fdcap; i++)
    if(curproc->ofile[i])
      np->ofile[i] = filedup(curproc->ofile[i]);
  memmove(np->closeexec, curproc->closeexec, sizeof(np->closeexec));
  np->fdsoft = curproc->fdsoft;
  np->fdhard = curproc->fdhard;
  np->cwd = idup(curproc->cwd);
  if(curproc->ctty)
    np->ctty = filedup(curproc->ctty);

  safestrcpy(np->name, curproc->name, sizeof(curproc->name));
  np->argvlen = curproc->argvlen;
  memmove(np->argvdata, curproc->argvdata, np->argvlen);

  pid = np->pid;

  acquire(&ptable.lock);

  np->parent = curproc;
  np->pgid = job < 0 ? curproc->pgid : np->pid;
  np->sid = job == JOB_SESSION ? np->pid : curproc->sid;
  if(job == JOB_FOREGROUND || job == JOB_SESSION){
    int *foreground = foreground_slot(curproc);
    if(*foreground != curproc->pgid){
      // only the foreground group can hand the terminal to a new job
      np->pgid = curproc->pgid;
    } else {
      *foreground = np->pgid;
    }
  }
  np->state = RUNNABLE;

  release(&ptable.lock);

  return pid;
}

// fork a child in the callers process group
int
fork(void)
{
  return forkin(-1);
}

// keep an exited process in the table until its parent collects it
void
procexit(int status)
{
  struct proc *curproc = myproc();
  struct proc *p;
  int fd;

  if(curproc == initproc)
    panic("init exiting");

  fbunmapuser(curproc);
  ttyrestore();
  dropctty();

  // close all open files
  for(fd = 0; fd < curproc->fdcap; fd++){
    if(curproc->ofile[fd]){
      fileclose(curproc->ofile[fd]);
      curproc->ofile[fd] = 0;
    }
  }

  fdfree(curproc);
  begin_op();
  iput(curproc->cwd);
  end_op();
  unveilfree(curproc);
  curproc->cwd = 0;

  acquire(&ptable.lock);

  curproc->xstatus = curproc->killed ? curproc->killed : status;

  // pass abandoned children to init
  EACH_PROC(p){
    if(p->parent == curproc){
      p->parent = initproc;
      if(p->state == ZOMBIE)
        child_event(p);
    }
  }

  // jump into the scheduler never to return
  curproc->state = ZOMBIE;
  child_event(curproc);
  sched();
  panic("zombie exit");
}

void
exit(void)
{
  procexit(0);
}

int
procgroupid(struct proc *p, uint gid, int real)
{
  if((real ? p->rgid : p->gid) == gid)
    return 1;
  for(int i = 0; i < p->ngroups; i++)
    if(p->groups[i] == gid)
      return 1;
  return 0;
}

int
procgroup(struct proc *p, uint gid)
{
  return procgroupid(p, gid, 0);
}

void
procrootexec(void)
{
  struct proc *p = myproc();
  acquire(&ptable.lock);
  p->uid = p->gid = p->ruid = p->rgid = p->suid = p->sgid = 0;
  p->credchanged = 1;
  p->ngroups = 0;
  memset(p->groups, 0, sizeof(p->groups));
  p->umask = 0077;
  p->pending = p->sigmask = p->sigoldmask = 0;
  p->suspend_active = 0;
  p->alarm_seconds = p->alarm_ticks = 0;
  p->insignal = 0;
  p->sigtramp = 0;
  memset(p->handlers, 0, sizeof(p->handlers));
  memset(p->handlermask, 0, sizeof(p->handlermask));
  release(&ptable.lock);
}

// process table readers use this same lock for credential checks
int
procsetid(int id, int group, int legacy)
{
  struct proc *p = myproc();
  int result;

  acquire(&ptable.lock);
  result = credset(p, group, -1, id, -1, legacy ? CRED_LEGACY : CRED_POSIX);
  release(&ptable.lock);
  return legacy && result < 0 ? -1 : result;
}

int
procsetresid(int group, int r, int e, int s)
{
  int result;

  acquire(&ptable.lock);
  result = credset(myproc(), group, r, e, s, CRED_RES);
  release(&ptable.lock);
  return result;
}

void
procsetgroups(int n, uint *groups)
{
  struct proc *p = myproc();

  acquire(&ptable.lock);
  if(n == p->ngroups && (!n || !memcmp(p->groups, groups, n*sizeof(uint)))){
    release(&ptable.lock);
    return;
  }
  memset(p->groups, 0, sizeof(p->groups));
  if(n)
    memmove(p->groups, groups, n*sizeof(uint));
  p->ngroups = n;
  p->credchanged = 1;
  p->argvlen = 0;
  memset(p->argvdata, 0, PROCARGV_MAX);
  release(&ptable.lock);
}

int
parentpid(void)
{
  struct proc *p = myproc();
  int pid;

  acquire(&ptable.lock);
  pid = p->parent ? p->parent->pid : 0;
  release(&ptable.lock);
  return pid;
}

static uint
addticks(uint a, uint b)
{
  return a > ~0U - b ? ~0U : a + b;
}

static int
reap(struct proc *p)
{
  int pid = p->pid;

  KASSERT(holding(&ptable.lock) && p->state == ZOMBIE);
  if(p->parent){
    p->parent->child_user_ticks = addticks(p->parent->child_user_ticks, addticks(p->user_ticks, p->child_user_ticks));
    p->parent->child_system_ticks = addticks(p->parent->child_system_ticks, addticks(p->system_ticks, p->child_system_ticks));
  }
  kstackfree(p);
  freevm(p->pgdir);
  p->pgdir = 0;
  procslotfree(ptable.proc, p);
  return pid;
}

// collect a matching child event a stopped child stays in the table
int
procwait(int selector, int *status, int options)
{
  struct proc *child, *self = myproc();
  int havekids, pid, code;

  if(selector == (-2147483647 - 1))
    return -P9_ECHILD;
  acquire(&ptable.lock);
  for(;;){
    havekids = 0;
    EACH_PROC(child){
      if(child->parent != self ||
         (selector > 0 && child->pid != selector) ||
         (selector == 0 && child->pgid != self->pgid) ||
         (selector < -1 && child->pgid != -selector))
        continue;
      havekids = 1;
      pid = child->pid;
      if(child->state == ZOMBIE){
        code = child->xstatus;
        reap(child);
      } else if((options & WUNTRACED) && child->stop_notice){
        code = child->stop_notice << 8 | 0x7f;
        child->stop_notice = 0;
      } else if((options & WCONTINUED) && child->cont_notice){
        code = 0xffff;
        child->cont_notice = 0;
      } else {
        continue;
      }
      if(status)
        *status = code;
      release(&ptable.lock);
      return pid;
    }
    if(!havekids){
      release(&ptable.lock);
      return -P9_ECHILD;
    }
    if(options & WNOHANG){
      release(&ptable.lock);
      return 0;
    }
    if(interrupted(self)){
      release(&ptable.lock);
      return -P9_EINTR;
    }
    sleep(self, &ptable.lock);
  }
}

int
wait(void)
{
  int rc = procwait(-1, 0, 0);
  return rc < 0 ? -1 : rc;
}

//PAGEBREAK: 42
// each cpu runs this loop after startup
// a runnable process takes over until it yields sleeps or exits
void
scheduler(void)
{
  struct proc *p;
  struct cpu *c = mycpu();
  c->proc = 0;
  
  for(;;){
    int ran = 0;

    cli();

    // loop over process table looking for process to run
    acquire(&ptable.lock);
    EACH_PROC(p){
      if(p->state != RUNNABLE)
        continue;

      // Switch to chosen process.  It is the process's job
      // to release ptable.lock and then reacquire it
      // before jumping back to us
      ran = 1;
      c->intena = 1;
      c->proc = p;
      switchuvm(p);
      p->state = RUNNING;

      if(p->fpvalid)
        fpurestore(p->fpstate);
      else
        fpureset();
      swtch(&(c->scheduler), p->context);
      fpusave(p->fpstate);
      p->fpvalid = 1;
      switchkvm();
      kguardcpu();

      // process is done running for now
      // It should have changed its p->state before coming back.
      c->proc = 0;
    }
    c->intena = 0;
    release(&ptable.lock);

    // enable interrupts and sleep without a gap between the two instructions
    if(!ran)
      asm volatile("sti; hlt" : : : "memory");
    else
      sti();

  }
}

// set the process state and hold only ptable lock before calling sched
// save the interrupt state with this kernel thread so it follows the thread
// if the scheduler resumes it on another cpu
void
sched(void)
{
  int intena;
  struct proc *p = myproc();

  if(!holding(&ptable.lock))
    panic("sched ptable.lock");
  if(mycpu()->ncli != 1)
    panic("sched locks");
  if(p->state == RUNNING)
    panic("sched running");
  if(readeflags()&FL_IF)
    panic("sched interruptible");
  intena = mycpu()->intena;
  swtch(&p->context, mycpu()->scheduler);
  mycpu()->intena = intena;
}

// give up the cpu for one scheduling round
void
yield(void)
{
  acquire(&ptable.lock);  //DOC: yieldlock
  myproc()->state = RUNNABLE;
  sched();
  release(&ptable.lock);
}

// a new child starts here on its first turn through the scheduler
void
forkret(void)
{
  static int first = 1;
  // Still holding ptable.lock from scheduler.
  release(&ptable.lock);

  if (first) {
    // some initialization functions must be run in the context
    // of a regular process (e.g., they call sleep), and thus cannot
    // be run from main().
    first = 0;
#ifdef P9_LEGACY_ROOT
    binit();
    legacydiskinit();
    iinit(ROOTDEV);
    initlog(ROOTDEV);
#else
    iinit();
#endif
    usbinit();
    ext2init();
    myproc()->cwd = namei("/");
    if(!myproc()->cwd)
      panic("root inode unavailable");
    ext2mountdata();
    uhciinit();
  }

  // Return to "caller", actually trapret (see allocproc).
}

// atomically release lock and sleep on chan
// reacquires lock when awakened
static int
sleep1(void *chan, struct spinlock *lk, int interruptible)
{
  struct proc *p = myproc();
  
  if(p == 0)
    panic("sleep");

  if(lk == 0)
    panic("sleep without lk");

  // take ptable lock before dropping the callers lock wakeup also
  // takes ptable lock so it sees the process once it is ready to sleep
  if(lk != &ptable.lock){  //DOC: sleeplock0
    acquire(&ptable.lock);  //DOC: sleeplock1
    release(lk);
  }
  int interrupted_wait = 0, sig = interruptible ? nextsignal(p) : 0;
  if(interruptible && interrupted(p)){
    interrupted_wait = 1;
  } else if(sig && ((1U << sig) & STOP_MASK) && !p->handlers[sig]){
    stop_current(p, sig);
  } else {
    p->chan = chan;
    p->state = SLEEPING;
    sched();
    p->chan = 0;
  }

  // reacquire original lock
  if(lk != &ptable.lock){  //DOC: sleeplock2
    release(&ptable.lock);
    acquire(lk);
  }
  return interrupted_wait ? -1 : 0;
}

void
sleep(void *chan, struct spinlock *lk)
{
  sleep1(chan, lk, lk == &ptable.lock);
}

int
sleepintr(void *chan, struct spinlock *lk)
{
  return sleep1(chan, lk, 1);
}

//PAGEBREAK!
// wake up all processes sleeping on chan
// the ptable lock must be held
static void
wakeup1(void *chan)
{
  struct proc *p;

  EACH_PROC(p)
    if(p->state == SLEEPING && p->chan == chan)
      p->state = RUNNABLE;
}

// wake up all processes sleeping on chan
void
wakeup(void *chan)
{
  acquire(&ptable.lock);
  wakeup1(chan);
  release(&ptable.lock);
}

// the original kill pid syscall still means an unconditional kill
int
kill(int pid)
{
  return pid > 0 && procsignal(pid, SIGKILL) == 0 ? 0 : -1;
}

static const char *const procstates[] = {
  [UNUSED] = "unused", [EMBRYO] = "embryo", [SLEEPING] = "sleep",
  [STOPPED] = "stop", [RUNNABLE] = "runble", [RUNNING] = "run",
  [ZOMBIE] = "zombie"
};

/* never hold the process table lock while printing to the console */
void
procdump(void)
{
  for(int slot = 0; slot < NPROC; slot++){
    struct proc *p;
    int pid;
    enum procstate state;
    char name[16];
    uptr pc[10] = {0};

    if(!tryacquire(&ptable.lock)){
      cprintf("process table busy\n");
      return;
    }
    p = ptable.proc[slot];
    if(!p || p->state == EMBRYO){
      release(&ptable.lock);
      continue;
    }
    pid = p->pid;
    state = p->state;
    safestrcpy(name, p->name, sizeof(name));
    if(state == SLEEPING){
      struct context *context = kstackptr(p, (uptr)p->context, sizeof *context);
      uptr frame = context ? context->ebp : 0;

      for(int i = 0; i < NELEM(pc); i++){
        uptr *words = kstackptr(p, frame, 2 * sizeof(uptr));
        if(!words || frame % sizeof(uptr))
          break;
        pc[i] = words[1];
        if(words[0] <= frame)
          break;
        frame = words[0];
      }
    }
    release(&ptable.lock);
    cprintf("%d %s %s", pid, procstates[state], name);
    for(int i = 0; i < 10 && pc[i]; i++)
      cprintf(" %p", (void*)pc[i]);
    cprintf("\n");
  }
}

int
cps(void)
{
  struct entry {
    int pid;
    enum procstate state;
    char name[16];
  } *list;
  struct proc *p;
  int count = 0;

  _Static_assert(NPROC * sizeof(*list) <= PGSIZE, "process listing exceeds a page");
  list = (struct entry*)kalloc();
  if(!list)
    return -1;
  acquire(&ptable.lock);
  EACH_PROC(p){
    if(p->state == EMBRYO)
      continue;
    list[count].pid = p->pid;
    list[count].state = p->state;
    safestrcpy(list[count].name, p->name, sizeof(list[count].name));
    count++;
  }
  release(&ptable.lock);

  cprintf("PID\tSTATE\tNAME\n");
  for(int i = 0; i < count; i++)
    cprintf("%d\t%s\t%s\n", list[i].pid, procstates[list[i].state], list[i].name);
  kfree((char*)list);
  return 22;
}

int
procsnapshot(struct procinfo *out, int limit)
{
  static const char states[] = {
    [EMBRYO] = 'I', [SLEEPING] = 'S', [STOPPED] = 'T',
    [RUNNABLE] = 'R', [RUNNING] = 'R', [ZOMBIE] = 'Z'
  };
  struct proc *p;
  int count = 0;

  acquire(&ptable.lock);
  EACH_PROC(p){
    if(count == limit)
      break;
    if(p->state == UNUSED || p->state == EMBRYO)
      continue;
    memset(out, 0, sizeof(*out));
    out->pid = p->pid;
    out->ppid = p->parent ? p->parent->pid : 0;
    out->pgid = p->pgid;
    out->uid = p->uid;
    out->gid = p->gid;
    out->size = p->sz;
    out->state = states[p->state];
    safestrcpy(out->name, p->name, sizeof(out->name));
    out++;
    count++;
  }
  release(&ptable.lock);
  return count;
}

// terminal job control uses one foreground group for the system console
int
ttyforeground(void)
{
  int yes;
  struct proc *p = myproc();
  acquire(&ptable.lock);
  yes = p && !p->ctty && p->pgid == ttyfg;
  release(&ptable.lock);
  return yes;
}

// a stopped or background reader gives the console back to the shell
int
ttyinputowner(struct pty *terminal)
{
  struct proc *p;
  int pid = 0;

  acquire(&ptable.lock);
  int foreground = terminal ? *ptyforeground(terminal) : ttyfg;
  EACH_PROC(p){
    if(p->tty_cbreak && (p->ctty ? p->ctty->pty : 0) == terminal && p->pgid == foreground &&
       (p->state == SLEEPING || p->state == RUNNABLE || p->state == RUNNING)){
      pid = p->pid;
      break;
    }
  }
  release(&ptable.lock);
  return pid;
}

int
ttysetcbreak(struct pty *terminal, int enable)
{
  struct proc *p = myproc();
  int result = -1;

  acquire(&ptable.lock);
  int foreground = terminal ? *ptyforeground(terminal) : ttyfg;
  if((p->ctty ? p->ctty->pty : 0) == terminal && (!enable || p->pgid == foreground)){
    p->tty_cbreak = enable;
    result = 0;
  }
  release(&ptable.lock);
  return result;
}

static int
validsignal(int sig)
{
  return sig == SIGHUP || sig == SIGINT || sig == SIGQUIT || sig == SIGKILL ||
         sig == SIGSEGV || sig == SIGPIPE || sig == SIGTERM || sig == SIGCHLD ||
         sig == SIGCONT || sig == SIGSTOP || sig == SIGTSTP || sig == SIGTTIN || sig == SIGWINCH ||
         sig == SIGTTOU || sig == SIGALRM || sig == SIGUSR1 || sig == SIGUSR2 || sig == SIGABRT;
}

// a caught signal waits until the current handler returns stops are
// serviced at the next safe point even when a handler is running
static int
nextsignal(struct proc *p)
{
  int sig;
  for(sig = 1; sig < NSIG; sig++)
    if(((p->pending & ~p->sigmask) & (1U << sig)) && (!p->insignal || p->handlers[sig] == 0))
      return sig;
  return 0;
}

static int
interrupted(struct proc *p)
{
  int sig = nextsignal(p);
  return p->killed || (sig && (!((1U << sig) & STOP_MASK) || p->handlers[sig] > 1));
}

static void
child_event(struct proc *p)
{
  if(p->parent){
    wakeup1(p->parent);
    sendsignal(p->parent, SIGCHLD);
  }
  wakeup1(&ttyfg);
}

static void
stop_current(struct proc *p, int sig)
{
  p->pending &= ~STOP_MASK;
  p->state = STOPPED;
  p->stop_notice = sig;
  p->cont_notice = 0;
  child_event(p);
  sched();
}

static void
resume_locked(struct proc *p)
{
  p->pending &= ~STOP_MASK;
  if(p->state == STOPPED){
    p->state = RUNNABLE;
    p->stop_notice = 0;
    p->cont_notice = 1;
    child_event(p);
  }
}

// hold ptable lock while queuing a signal or changing a childs state
static void
sendsignal(struct proc *p, int sig)
{
  if(p == initproc || p->state < SLEEPING || p->state == ZOMBIE)
    return;
  if(sig == SIGKILL){
    p->killed = SIGKILL;
    if(p->state == SLEEPING || p->state == STOPPED)
      p->state = RUNNABLE;
    return;
  }
  if(sig == SIGCONT)
    resume_locked(p);
  if(p->handlers[sig] == 1 || ((sig == SIGCHLD || sig == SIGCONT || sig == SIGWINCH) && !p->handlers[sig]))
    return;
  if((1U << sig) & STOP_MASK)
    p->pending &= ~(1U << SIGCONT);
  p->pending |= 1U << sig;
  if(p->state == SLEEPING &&
     (interrupted(p) || (p->pending & ~p->sigmask & STOP_MASK)))
    p->state = RUNNABLE;
}

int
procsignal(int selector, int sig)
{
  struct proc *p, *self = myproc();
  int result = -P9_ESRCH;

  if((sig && !validsignal(sig)) || selector == (-2147483647 - 1))
    return -P9_EINVAL;
  acquire(&ptable.lock);
  EACH_PROC(p){
    if(p->state < SLEEPING || p->state == ZOMBIE ||
       (p == initproc && selector == -1))
      continue;
    if((selector > 0 && p->pid != selector) ||
       (selector == 0 && p->pgid != self->pgid) ||
       (selector == -1 && p == self) ||
       (selector < -1 && p->pgid != -selector))
      continue;
    if((p == initproc && sig) ||
       (!credsignal(self, p) &&
        (sig != SIGCONT || p->sid != self->sid))){
      if(result < 0)
        result = -P9_EPERM;
      continue;
    }
    if(sig)
      sendsignal(p, sig);
    result = 0;
  }
  release(&ptable.lock);
  return result;
}

// queue the signal for each member of the foreground group
void
ttysignal(int sig)
{
  struct proc *p;

  acquire(&ptable.lock);
  EACH_PROC(p)
    if(!p->ctty && p->pgid == ttyfg)
      sendsignal(p, sig);
  release(&ptable.lock);
}

int
ptyassign(struct file *f)
{
  struct proc *p = myproc();
  if(p->sid != p->pid || p->ctty)
    return -1;
  struct file *ref = filedup(f);
  acquire(&ptable.lock);
  p->ctty = ref;
  *ptyforeground(f->pty) = p->pgid;
  release(&ptable.lock);
  return 0;
}

void
ptysignal(struct pty *pty, int sig)
{
  struct proc *p;
  acquire(&ptable.lock);
  int group = *ptyforeground(pty);
  EACH_PROC(p){
    if(p->state >= SLEEPING && p->state != ZOMBIE &&
       p->ctty && p->ctty->pty == pty && (sig == SIGHUP || p->pgid == group)){
      if(sig == SIGHUP)
        sendsignal(p, SIGCONT);
      sendsignal(p, sig);
    }
  }
  release(&ptable.lock);
}

int
ttyreadcheck(struct pty *pty)
{
  struct proc *self = myproc(), *p;
  int result = 0;
  acquire(&ptable.lock);
  if((self->ctty ? self->ctty->pty == pty : !pty) && *foreground_slot(self) != self->pgid){
    result = -P9_EIO;
    if(self->handlers[SIGTTIN] != 1 && !(self->sigmask & (1U << SIGTTIN))){
      EACH_PROC(p)
        if(p->state >= SLEEPING && p->state != ZOMBIE &&
           (p->ctty ? p->ctty->pty == pty : !pty) && p->sid == self->sid && p->pgid == self->pgid)
          sendsignal(p, SIGTTIN);
      result = -P9_EINTR;
    }
  }
  release(&ptable.lock);
  return result;
}

int
ptyreadcheck(struct pty *pty)
{
  return ttyreadcheck(pty);
}

// poll or wait for a child job job resume also puts it in the foreground
int
jobctl(int pid, int mode, int *status)
{
  struct proc *p, *leader, *self = myproc();
  int active, stopped;
  int group;

  acquire(&ptable.lock);
  int *foreground = foreground_slot(self);
  EACH_PROC(leader)
    if(leader->pid == pid && leader->parent == self)
      break;
  if(!leader){
    release(&ptable.lock);
    return -1;
  }
  group = leader->pgid;
  if(group != self->pgid &&
     (mode == JOB_CONT_BACKGROUND || (mode == JOB_RESUME && *foreground == self->pgid))){
    if(mode == JOB_RESUME)
      *foreground = group;
    EACH_PROC(p){
      if(p->pgid != group || p->state == UNUSED)
        continue;
      sendsignal(p, SIGCONT);
    }
  }
  for(;;){
    if(self == initproc){
      EACH_PROC(p)
        if(p != leader && p->parent == self && p->state == ZOMBIE)
          reap(p);
    }
    // end the rest of the login session before bringing back the prompt
    if(self == initproc && leader->state == ZOMBIE){
      *foreground = self->pgid;
      EACH_PROC(p){
        if(p == leader || p->state < SLEEPING || p->state == ZOMBIE ||
           p->console_session != leader->console_session)
          continue;
        sendsignal(p, SIGKILL);
      }
    }
    active = stopped = 0;
    EACH_PROC(p){
      if((self == initproc ? p->console_session != leader->console_session :
          group == self->pgid ? p != leader : p->pgid != group) ||
         p->state == UNUSED || p->state == ZOMBIE)
        continue;
      if(p->state == STOPPED)
        stopped++;
      else
        active++;
    }
    // the shell can take the terminal back when the whole job stops or exits
    if(active == 0){
      if(mode != JOB_POLL && mode != JOB_CONT_BACKGROUND && *foreground == group)
        *foreground = self->pgid;
      if(stopped == 0){
        if(status)
          *status = leader->xstatus;
        reap(leader);
      }
      release(&ptable.lock);
      return stopped ? JOB_STOPPED : 0;
    }
    if(mode == JOB_POLL || mode == JOB_CONT_BACKGROUND || interrupted(self)){
      if((mode == JOB_FOREGROUND || mode == JOB_RESUME) && *foreground == group)
        *foreground = self->pgid;
      release(&ptable.lock);
      return JOB_RUNNING;
    }
    sleep(&ttyfg, &ptable.lock);
  }
}

int
setsignal2(int sig, uint handler, uint trampoline, uint mask, uint *oldmask)
{
  struct proc *p = myproc();
  int old;

  if(!validsignal(sig) ||
     (handler != ~0U && (sig == SIGKILL || sig == SIGSTOP ||
      (handler > 1 && (handler >= p->sz || !trampoline || trampoline >= p->sz ||
                       !userpage(p->pgdir, handler, 0) ||
                       !userpage(p->pgdir, trampoline, 0))))))
    return -1;
  acquire(&ptable.lock);
  old = p->handlers[sig];
  if(oldmask)
    *oldmask = p->handlermask[sig];
  if(handler == ~0U){
    release(&ptable.lock);
    return old;
  }
  p->handlers[sig] = handler;
  p->handlermask[sig] = mask & (P9_SA_RESTART |
    (((1U << NSIG) - 2) & ~((1U << SIGKILL) | (1U << SIGSTOP))));
  if(handler > 1)
    p->sigtramp = trampoline;
  if(handler == 1 || (!handler && (sig == SIGCHLD || sig == SIGCONT || sig == SIGWINCH)))
    p->pending &= ~(1U << sig);
  release(&ptable.lock);
  return old;
}

int
setsignalx(int sig, uint handler, uint trampoline, uint mask, uint *oldmask)
{
  int result = setsignal2(sig, handler, trampoline, mask & ~P9_SA_RESTART, oldmask);

  if(result >= 0 && oldmask)
    *oldmask &= ~P9_SA_RESTART;
  return result;
}

int
setsignal(int sig, uint handler, uint trampoline)
{
  if(handler == ~0U)
    return -1;
  return setsignalx(sig, handler, trampoline, 0, 0);
}

void
fpuexec(void)
{
  fpureset();
}

void
signalexec(void)
{
  struct proc *p = myproc();
  int i;

  acquire(&ptable.lock);
  p->insignal = 0;
  p->suspend_active = 0;
  p->execed = 1;
  for(i = 1; i < NSIG; i++){
    if(p->handlers[i] > 1){
      p->handlers[i] = 0;
      p->handlermask[i] = 0;
    }
  }
  if(!p->handlers[SIGCHLD])
    p->pending &= ~(1U << SIGCHLD);
  if(!p->handlers[SIGCONT])
    p->pending &= ~(1U << SIGCONT);
  if(!p->handlers[SIGWINCH])
    p->pending &= ~(1U << SIGWINCH);
  release(&ptable.lock);
}

int
signalreturn(void)
{
  struct proc *p = myproc();

  if(!p->insignal)
    return -1;
  // validate even our kernel owned saved frame before returning to user mode
  // never restore privileged flags from a user supplied frame
  struct trapframe *saved = &p->sigframe;
  if((saved->cs != ((SEG_UCODE << 3) | DPL_USER)
      ) || saved->ss != ((SEG_UDATA << 3) | DPL_USER) ||
     (saved->eflags & ((3U << 12) | (1U << 14) | (1U << 17))) ||
     saved->eip >= p->sz || saved->esp > p->sz ||
     !userpage(p->pgdir, saved->eip, 0))
    return -1;
  acquire(&ptable.lock);
  *p->tf = *saved;
  p->sigmask = p->sigoldmask & ~((1U << SIGKILL) | (1U << SIGSTOP));
  p->insignal = 0;
  release(&ptable.lock);
  fpurestore(p->fpsignal);
  return 0;
}

void
signaldeliver(struct trapframe *tf, int restart)
{
  struct proc *p = myproc();
  uint handler, frame[2], sp;
  int sig;

again:
  if(p->killed)
    exit();
  acquire(&ptable.lock);
  sig = nextsignal(p);
  if(!sig){
    if(p->suspend_active){
      p->sigmask = p->suspend_mask;
      p->suspend_active = 0;
      release(&ptable.lock);
      goto again;
    }
    release(&ptable.lock);
    return;
  }
  handler = p->handlers[sig];
  if(((1U << sig) & STOP_MASK) && handler == 0){
    stop_current(p, sig);
    release(&ptable.lock);
    goto again;
  }
  p->pending &= ~(1U << sig);
  release(&ptable.lock);
  if(handler == 1 || (!handler && (sig == SIGCHLD || sig == SIGCONT || sig == SIGWINCH)))
    goto again;
  if(handler == 0){
    int status = sig;
    if(sig == SIGQUIT && coredump(tf))
      status |= 0x80;
    procexit(status);
  }
  // a handler or trampoline may have been unmapped since registration
  if(handler >= p->sz || p->sigtramp >= p->sz ||
     !userpage(p->pgdir, handler, 0) || !userpage(p->pgdir, p->sigtramp, 0))
    procexit(SIGSEGV);
  // enter the handler as if user code had called it its return path
  // restores the saved registers and resumes the interrupted code
  {
    frame[0] = p->sigtramp;
    frame[1] = sig;
    if(tf->esp < sizeof(frame) || tf->esp > p->sz)
      procexit(SIGSEGV);
    sp = tf->esp - sizeof(frame);
    if(copyout(p->pgdir, sp, frame, sizeof(frame)) < 0)
      procexit(SIGSEGV);
  }
  p->sigframe = *tf;
  sigrestartframe(p, &p->sigframe, restart, p->handlermask[sig]);
  fpusave(p->fpsignal);
  acquire(&ptable.lock);
  p->sigoldmask = p->suspend_active ? p->suspend_mask : p->sigmask;
  p->suspend_active = 0;
  p->sigmask |= (p->handlermask[sig] & ~P9_SA_RESTART) | (1U << sig);
  p->insignal = 1;
  release(&ptable.lock);
  tf->esp = sp;
  tf->eip = handler;
  // on entry to a signal handler enter a c handler with tf df and ac
  // clear the original user flags are retained in the saved frame
  tf->eflags &= ~((1U << 8) | (1U << 10) | (1U << 18));
}

int
newsession(void)
{
  struct proc *p = myproc();
  int result = -1;

  acquire(&ptable.lock);
  if(p->pgid != p->pid){
    p->pgid = p->sid = p->pid;
    result = p->pid;
  }
  release(&ptable.lock);
  if(result > 0)
    dropctty();
  return result;
}

uint
signalmask(int mode, uint mask)
{
  struct proc *p = myproc();
  uint old;

  mask &= ((1U << NSIG) - 2) & ~((1U << SIGKILL) | (1U << SIGSTOP));
  acquire(&ptable.lock);
  old = p->sigmask;
  if(mode == 0)
    p->sigmask |= mask;
  if(mode == 1)
    p->sigmask &= ~mask;
  if(mode == 2)
    p->sigmask = mask;
  release(&ptable.lock);
  return old;
}

int
pgroup(int op, int pid, int group)
{
  struct proc *self=myproc(), *p, *q;
  int rc=-P9_ESRCH;
  if(pid<0 || (op==P9_PG_SET && group<0)) return -P9_EINVAL;
  if(!pid) pid=self->pid;
  acquire(&ptable.lock);
  EACH_PROC(p)
    if(p->state>=SLEEPING && p->pid==pid) break;
  if(!p) goto out;
  if(op==P9_PG_GET){ rc=p->pgid; goto out; }
  if(op==P9_SID_GET){ rc=p->sid; goto out; }
  if(op!=P9_PG_SET){ rc=-P9_EINVAL; goto out; }
  if(p!=self && p->parent!=self) goto out;
  if(p!=self && p->execed){ rc=-P9_EACCES; goto out; }
  if(p->sid!=self->sid || p->sid==p->pid){ rc=-P9_EPERM; goto out; }
  if(!group) group=pid;
  if(group!=pid){
    EACH_PROC(q)
      if(q->state>=SLEEPING && q->sid==self->sid && q->pgid==group) break;
    if(!q){ rc=-P9_EPERM; goto out; }
  }
  p->pgid=group;
  rc=0;
out:
  release(&ptable.lock);
  return rc;
}

int
sigstate(int op, int restore, struct p9_sigstate *state)
{
  struct proc *p=myproc();
  int rc=0;
  acquire(&ptable.lock);
  if(op==P9_SIGSTATE_GET){
    state->mask=p->sigmask;
    state->active=p->insignal;
  } else if(op==P9_SIGSTATE_PENDING){
    state->mask=p->pending & p->sigmask;
    state->active=0;
  } else if(op==P9_SIGSTATE_RESTORE && (state->active==0 || (state->active==1 && p->insignal))){
    if(!state->active && p->insignal){
      p->insignal=0;
      if(!restore) p->sigmask=p->sigoldmask;
    }
    if(restore) p->sigmask=state->mask & (((1U<<NSIG)-2)&~((1U<<SIGKILL)|(1U<<SIGSTOP)));
  } else rc=-P9_EINVAL;
  release(&ptable.lock);
  return rc;
}

int
ttygroup(struct file *f, int set, int *group)
{
  struct proc *self = myproc(), *p;
  int result = -P9_ENOTTY;
  struct pty *terminal = f->type == FD_PTY ? f->pty : 0;
  acquire(&ptable.lock);
  if(terminal ? (f->ptymaster || !self->ctty || self->ctty->pty != terminal) :
     (self->ctty || !self->console_session || self->sid != self->console_session))
    goto out;
  int *fg = foreground_slot(self);
  if(!set){
    *group = *fg;
    result = 0;
    goto out;
  }
  if(*group <= 0){ result = -P9_EINVAL; goto out; }
  result = -P9_EPERM;
  EACH_PROC(p)
    if(p->state >= SLEEPING && p->state != ZOMBIE && p->sid == self->sid &&
       (p->ctty ? p->ctty->pty == terminal : !terminal) && p->pgid == *group)
      break;
  if(!p) goto out;
  if(*fg != self->pgid && self->handlers[SIGTTOU] != 1 && !(self->sigmask & (1U << SIGTTOU))){
    EACH_PROC(p)
      if(p->sid == self->sid && p->pgid == self->pgid)
        sendsignal(p, SIGTTOU);
    result = -P9_EINTR;
    goto out;
  }
  *fg = *group;
  result = 0;
out:
  release(&ptable.lock);
  return result;
}

int
procsigsuspend(uint mask)
{
  struct proc *p = myproc();
  acquire(&ptable.lock);
  uint old = p->sigmask;
  p->sigmask = mask & (((1U << NSIG) - 2) & ~((1U << SIGKILL) | (1U << SIGSTOP)));
  for(;;){
    int sig = nextsignal(p);
    if(p->killed || sig){
      if(!p->killed && ((1U << sig) & STOP_MASK) && !p->handlers[sig]){
        stop_current(p, sig);
        continue;
      }
      p->suspend_mask = old;
      p->suspend_active = 1;
      release(&ptable.lock);
      return -P9_EINTR;
    }
    sleep(p, &ptable.lock);
  }
}

uint
procalarm(uint seconds)
{
  struct proc *p = myproc();
  acquire(&ptable.lock);
  uint previous = p->alarm_seconds;
  p->alarm_seconds = seconds;
  p->alarm_ticks = seconds ? P9_HZ : 0;
  release(&ptable.lock);
  return previous;
}

void
proctick(int user, int global)
{
  struct proc *p = myproc();
  acquire(&ptable.lock);
  if(p && p->state == RUNNING){
    if(user) p->user_ticks = addticks(p->user_ticks, 1);
    else p->system_ticks = addticks(p->system_ticks, 1);
  }
  if(global){
    EACH_PROC(p){
      if(p->state < SLEEPING || p->state == ZOMBIE || !p->alarm_seconds) continue;
      if(--p->alarm_ticks == 0){
        if(--p->alarm_seconds == 0) sendsignal(p, SIGALRM);
        else p->alarm_ticks = P9_HZ;
      }
    }
  }
  release(&ptable.lock);
}

int
procrusage(int which, struct p9_rusage *out)
{
  struct proc *p = myproc();
  uint u, s;
  acquire(&ptable.lock);
  u = which ? p->child_user_ticks : p->user_ticks;
  s = which ? p->child_system_ticks : p->system_ticks;
  release(&ptable.lock);
  out->user = (struct timeval){u/P9_HZ, (u%P9_HZ)*(1000000/P9_HZ)};
  out->system = (struct timeval){s/P9_HZ, (s%P9_HZ)*(1000000/P9_HZ)};
  return 0;
}
