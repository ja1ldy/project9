/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include "xstate.h"
#include "filemap.h"

#include "trapframe.h"
#include "signal.h"
#include "procinfo.h"

#define USER_NATIVE(tf) 0

// per cpu state
struct cpu {
  uchar apicid;                // local apic id
  struct context *scheduler;   // swtch() here to enter scheduler
  struct taskstate ts;         // Used by x86 to find stack for interrupt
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

// per process state
struct proc {
  uint fbmaplen;
  struct filemap map[FILEMAP_COUNT];
  int fbmapwrite;
  uint sigmask, sigoldmask;
  uint handlermask[NSIG];
  int fpvalid;
  char fpstate[XSTATE_BYTES] __attribute__((aligned(XSTATE_ALIGN)));
  char fpsignal[XSTATE_BYTES] __attribute__((aligned(XSTATE_ALIGN)));
  uint heapbase;
  uint sz;                     // Size of process memory (bytes)
  pde_t* pgdir;                // page table
  char *kstack;                // bottom of kernel stack for this process
  enum procstate state;        // process state
  int pid;
  int uid, gid;
  uint umask;
  int sid;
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
  uint closeexec;
  uint fdsoft, fdhard;
  struct file *ofile[NOFILE];  // open files
  struct inode *cwd;           // current directory
  int argvlen;
  char argvdata[PROCARGV_MAX];
  char name[16];               // Process name (debugging)
};

// process memory is laid out contiguously low addresses first
// text
// original data and bss
// fixed size stack
// expandable heap
