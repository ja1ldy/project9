/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "../kernel/core.c"
extern int puts(const char *);
extern void abort(void) __attribute__((noreturn));
#define CHECK(x) do { if(!(x)){puts("core register test failed at " #x);abort();} } while(0)

int
main(void)
{
  struct trapframe src, dst, expected;

  memset(&src, 0xa5, sizeof(src));
  src.eax = 123;
  src.eip = 0x1000;
  src.esp = 0x2000;
  src.oesp = 0xfc001000;
  expected = src;
  expected.oesp = 0;
  expected.padding1 = expected.padding2 = expected.padding3 = expected.padding4 = 0;
  expected.padding5 = expected.padding6 = 0;
  core_registers(&dst, &src);
  CHECK(!memcmp(&dst, &expected, sizeof(dst)));
  CHECK(src.oesp == 0xfc001000 && src.padding1 == 0xa5a5);
  puts("core register export clears kernel stack address and segment padding");
  return 0;
}
