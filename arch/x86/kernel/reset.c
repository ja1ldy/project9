/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include "types.h"
#include "defs.h"
#include "memlayout.h"
#include "pci.h"
#include "x86.h"

#include "reset-sequence.inc"

void
pcreset(void)
{
  volatile uchar *vector = P2V(0x467);
  volatile uchar *warm = P2V(0x472);

  cli();
  /* discard the ap startup return vector and request a normal bios post */
  rtcprepareboot();
  for(int i = 0; i < 4; i++)
    vector[i] = 0;
  warm[0] = warm[1] = 0;
  resetsequence();
  if(cpuid() == 0){
    cprintf("reboot: processor reset fallback\n");
    /* an empty idt makes the next exception a processor shutdown */
    struct { ushort limit; uint base; } __attribute__((packed)) empty = {0, 0};
    asm volatile("lidt %0; int3" : : "m" (empty) : "memory");
  }
  cprintf("Project9: reset unavailable, halted\n");
  for(;;)
    asm volatile("hlt");
}

void
pcpoweroff(void)
{
  cli();
  acpipoweroff();
  if(pci_present(0x11111234)){
    outw(0x604, 0x2000);
    outw(0xb004, 0x2000);
  }
  cprintf("Project9: halted, power can be switched off\n");
  for(;;)
    asm volatile("hlt");
}
