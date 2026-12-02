/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "types.h"
#include "cpufeatures.h"
#include "mmu.h"
extern int puts(const char *);
extern void abort(void) __attribute__((noreturn));
#define CHECK(x) do { if(!(x)){puts("SMEP feature test failed at " #x);abort();} } while(0)

int
main(void)
{
  CHECK(CR4_SMEP == (1U << 20));
  CHECK(!x86_smep_supported(0, ~0U));
  CHECK(!x86_smep_supported(6, X86_SMEP));
  CHECK(!x86_smep_supported(7, 0));
  CHECK(!x86_smep_supported(7, ~X86_SMEP));
  CHECK(x86_smep_supported(7, X86_SMEP));
  CHECK(x86_smep_supported(13, ~0U));
  puts("SMEP CPUID leaf and feature gating tests passed");
  return 0;
}
