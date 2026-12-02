/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "types.h"
#include "defs.h"
#include "cpufeatures.h"
#include "mmu.h"

int
x86smepinit(void)
{
  uint regs[4], max;
  uptr cr4;

  if(!x86_has_cpuid())
    return 0;
  x86_cpuid(0, 0, regs);
  max = regs[0];
  if(max < 7)
    return 0;
  x86_cpuid(7, 0, regs);
  if(!x86_smep_supported(max, regs[1]))
    return 0;
  /* enable only after switching from the bootstrap identity map */
  asm volatile("mov %%cr4,%0" : "=r"(cr4));
  cr4 |= CR4_SMEP;
  asm volatile("mov %0,%%cr4" : : "r"(cr4) : "memory");
  asm volatile("mov %%cr4,%0" : "=r"(cr4));
  return !!(cr4 & CR4_SMEP);
}
