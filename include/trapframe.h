/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#ifndef PROJECT9_TRAPFRAME_H
#define PROJECT9_TRAPFRAME_H

#define trapframe32 trapframe
struct trapframe32 {
  // general registers in the order saved by pusha
  uint edi;
  uint esi;
  uint ebp;
  uint oesp;      // pusha saves this slot and popa skips it
  uint ebx;
  uint edx;
  uint ecx;
  uint eax;

  // segment registers and the trap number saved by the entry code
  ushort gs;
  ushort padding1;
  ushort fs;
  ushort padding2;
  ushort es;
  ushort padding3;
  ushort ds;
  ushort padding4;
  uint trapno;

  // the processor saves these fields on entry
  uint err;
  uint eip;
  ushort cs;
  ushort padding5;
  uint eflags;

  // the processor saves these only when the privilege level changes
  uint esp;
  ushort ss;
  ushort padding6;
};
#endif
