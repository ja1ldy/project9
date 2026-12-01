/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

// mutual exclusion lock
struct spinlock {
  uint locked;       // Is the lock held?

  // for debugging
  char *name;        // name of lock
  struct cpu *cpu;   // the cpu holding the lock
  uptr pcs[10];      // The call stack (an array of program counters)
                     // that locked the lock
};

