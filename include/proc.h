/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include "xstate.h"
#include "account.h"
#include "filemap.h"
#include "unveil.h"

#include "trapframe.h"
#include "signal.h"
#include "procinfo.h"

#define USER_NATIVE(tf) 0

// per cpu state
struct cpu {
  uchar apicid;                // local apic id
  struct context *scheduler;   // swtch() here to enter scheduler
  struct taskstate ts;         // Used by x86 to find stack for interrupt
  uint kguard;
  struct segdesc gdt[NSEGS];   // x86 global descriptor table
  volatile uint started;       // set by the cpu when it is ready to run
  int ncli;                    // depth of pushcli nesting
  int intena;                  // interrupt state before the first pushcli
  struct proc *proc;           // current process if this cpu is running one
};

extern struct cpu cpus[NCPU];
extern int ncpu;

//PAGEBREAK: 17
// these are the registers swtch s leaves on the kernel stack
// the segment registers stay the same and the caller saves eax ecx
// and edx the call to swtch put eip on the stack already
struct context {
  uint edi;
  uint esi;
  uint ebx;
  uint ebp;
  uint eip;
};

enum procstate { UNUSED, EMBRYO, SLEEPING, STOPPED, RUNNABLE, RUNNING, ZOMBIE };
enum credmode { CRED_RES, CRED_LEGACY, CRED_POSIX };

// per process state
struct proc {
  uint fbmaplen;
  struct filemap map[FILEMAP_COUNT];
  int fbmapwrite;
  uint sigmask, sigoldmask;
  uint suspend_mask;
  int suspend_active;
  uint alarm_seconds, alarm_ticks;
  uint user_ticks, system_ticks, child_user_ticks, child_system_ticks;
  uint handlermask[NSIG];
  int fpvalid;
  char fpstate[XSTATE_BYTES] __attribute__((aligned(XSTATE_ALIGN)));
  char fpsignal[XSTATE_BYTES] __attribute__((aligned(XSTATE_ALIGN)));
  uint heapbase;
  uint sz;                     // Size of process memory (bytes)
  pde_t* pgdir;                // page table
  uint kguard;
  int kguardseeded;
  char *kstack;                // bottom of kernel stack for this process
  enum procstate state;        // process state
  int pid;
  int slot;
  uint procsoft, prochard;
  int uid, gid;                /* effective ids */
  int ruid, rgid, suid, sgid;
  int credchanged;
  int pledged;
  uint promises, execpromises;
  int unveiled, unveillocked;
  struct unveilrule unveilrules[UNVEIL_MAX];
  int ngroups;
  uint groups[ACCOUNT_GROUPS];
  uint umask;
  int sid;
  int console_session;
  int execed;
  int pgid;                    // terminal process group
  int tty_cbreak;
  struct file *ctty;
  uint pending;
  uint handlers[NSIG];
  int xstatus;
  int stop_notice, cont_notice;
  uint sigtramp;
  int insignal;
  struct trapframe sigframe;
  struct proc *parent;         // parent process
  struct trapframe *tf;        // trap frame for current syscall
  struct context *context;     // swtch() here to run process
  void *chan;                  // if non zero sleeping on chan
  int killed;                  // signal forcing exit even during a handler
  uint closeexec[(NOFILE + 31) / 32];
  uint fdsoft, fdhard, fdcap;
  struct file **ofile;
  struct file *fdinline[FD_INLINE];
  struct inode *cwd;           // current directory
  int argvlen;
  char *argvdata;
  char name[16];               // Process name (debugging)
};

// process memory is laid out contiguously low addresses first
// text
// original data and bss
// fixed size stack
// expandable heap
