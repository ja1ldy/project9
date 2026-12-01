/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

// The local APIC manages internal (non-I/O) interrupts.
// See Chapter 8 & Appendix C of Intel processor manual volume 3.

#include "param.h"
#include "types.h"
#include "defs.h"
#include "memlayout.h"
#include "traps.h"
#include "mmu.h"
#include "p9abi.h"
#include "x86.h"

// Local APIC registers, divided by 4 for use as uint[] indices.
#define ID      (0x0020/4)   // id
#define VER     (0x0030/4)   // version
#define TPR     (0x0080/4)   // task priority
#define EOI     (0x00B0/4)   // eoi
#define SVR     (0x00F0/4)   // spurious interrupt vector
  #define ENABLE     0x00000100   // unit enable
#define ESR     (0x0280/4)   // error status
#define ICRLO   (0x0300/4)   // interrupt command
  #define INIT       0x00000500   // INIT/RESET
  #define STARTUP    0x00000600   // startup ipi
  #define DELIVS     0x00001000   // delivery status
  #define ASSERT     0x00004000   // Assert interrupt (vs deassert)
  #define DEASSERT   0x00000000
  #define LEVEL      0x00008000   // level triggered
  #define BCAST      0x00080000   // send to all apics including self
  #define BUSY       0x00001000
  #define FIXED      0x00000000
#define ICRHI   (0x0310/4)   // Interrupt Command [63:32]
#define TIMER   (0x0320/4)   // Local Vector Table 0 (TIMER)
  #define X1         0x0000000B   // divide counts by 1
  #define PERIODIC   0x00020000   // periodic
#define PCINT   (0x0340/4)   // performance counter lvt
#define LINT0   (0x0350/4)   // Local Vector Table 1 (LINT0)
#define LINT1   (0x0360/4)   // Local Vector Table 2 (LINT1)
#define ERROR   (0x0370/4)   // Local Vector Table 3 (ERROR)
  #define MASKED     0x00010000   // interrupt masked
#define TICR    (0x0380/4)   // timer initial count
#define TCCR    (0x0390/4)   // timer current count
#define TDCR    (0x03E0/4)   // timer divide configuration

volatile uint *lapic;  // Initialized in mp.c
static uint timer_count;
static int pitdelay(uint);

//PAGEBREAK!
static void
lapicw(int index, int value)
{
  lapic[index] = value;
  lapic[ID];  // wait for write to finish by reading
}

void
lapicinit(void)
{
  if(!lapic)
    return;

  // enable local apic set spurious interrupt vector
  lapicw(SVR, ENABLE | (T_IRQ0 + IRQ_SPURIOUS));

  lapicw(TDCR, X1);
  if(!timer_count){
    // measure two ticks on the bootstrap cpu before starting other cpus
    lapicw(TIMER, MASKED | (T_IRQ0 + IRQ_TIMER));
    lapicw(TICR, ~0U);
    if(pitdelay(2000000 / P9_HZ))
      timer_count = (~0U - lapic[TCCR]) / 2;
    if(!timer_count)
      timer_count = 10000000;
  }
  lapicw(TIMER, PERIODIC | (T_IRQ0 + IRQ_TIMER));
  lapicw(TICR, timer_count);

  // disable logical interrupt lines
  lapicw(LINT0, MASKED);
  lapicw(LINT1, MASKED);

  // disable performance counter overflow interrupts
  // on machines that provide that interrupt entry
  if(((lapic[VER]>>16) & 0xFF) >= 4)
    lapicw(PCINT, MASKED);

  // Map error interrupt to IRQ_ERROR.
  lapicw(ERROR, T_IRQ0 + IRQ_ERROR);

  // Clear error status register (requires back-to-back writes).
  lapicw(ESR, 0);
  lapicw(ESR, 0);

  // ack any outstanding interrupts
  lapicw(EOI, 0);

  // Enable interrupts on the APIC (but not on the processor).
  lapicw(TPR, 0);
}

int
lapicid(void)
{
  if (!lapic)
    return 0;
  return lapic[ID] >> 24;
}

// acknowledge interrupt
void
lapiceoi(void)
{
  if(lapic)
    lapicw(EOI, 0);
}

// spin for a given number of microseconds
// on real hardware would want to tune this dynamically
void
microdelay(int us)
{
}

// the bootstrap cpu uses pit channel two without changing the system timer
static int
pitdelay(uint us)
{
  uint count = (us * 1193 + 999)/1000;
  uchar previous = inb(0x61);

  if(!count || count > 65535)
    return 0;
  outb(0x61, previous & ~3);
  outb(0x43, 0xb0);
  outb(0x42, count);
  outb(0x42, count >> 8);
  outb(0x61, (previous & ~2) | 1);
  for(uint limit = 0; limit < 1000000 && !(inb(0x61) & 0x20); limit++)
    ;
  int complete = !!(inb(0x61) & 0x20);
  outb(0x61, previous & 3);
  return complete;
}

void
lapicdelay(uint us)
{
  pitdelay(us);
}

#define CMOS_PORT    0x70
#define CMOS_RETURN  0x71

// start additional processor running entry code at addr
// see appendix b of multiprocessor specification
void
lapicstartap(uchar apicid, uint addr)
{
  int i;
  ushort *wrv;

  // "The BSP must initialize CMOS shutdown code to 0AH
  // and the warm reset vector (DWORD based at 40:67) to point at
  // the AP startup code prior to the [universal startup algorithm]."
  outb(CMOS_PORT, 0xF);  // offset 0xF is shutdown code
  outb(CMOS_PORT+1, 0x0A);
  wrv = (ushort*)P2V((0x40<<4 | 0x67));  // warm reset vector
  wrv[0] = 0;
  wrv[1] = addr >> 4;

  // "Universal startup algorithm."
  // Send INIT (level-triggered) interrupt to reset other CPU.
  lapicw(ICRHI, apicid<<24);
  lapicw(ICRLO, INIT | LEVEL | ASSERT);
  lapicdelay(10000);
  lapicw(ICRLO, INIT | LEVEL);
  lapicdelay(200);

  // Send startup IPI (twice!) to enter code.
  // regular hardware is supposed to only accept a startup
  // when it is in the halted state due to an init so the second
  // should be ignored but it is part of the official intel algorithm
  // bochs complains about the second one too bad for bochs
  for(i = 0; i < 2; i++){
    lapicw(ICRHI, apicid<<24);
    lapicw(ICRLO, STARTUP | (addr>>12));
    lapicdelay(200);
  }
}
