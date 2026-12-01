/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "types.h"
#include "defs.h"
#include "memlayout.h"
#include "mmu.h"

extern int puts(const char *);
extern void abort(void) __attribute__((noreturn));
#define CHECK(x) do { if(!(x)){puts("usercopy test failed at " #x);abort();} } while(0)

static uchar pages[2][PGSIZE];
static int perms[2];

int
userpage(pde_t *pgdir, uint addr, int write)
{
  (void)pgdir;
  uint i = addr / PGSIZE;
  return i < 2 && perms[i] >= (write ? 2 : 1);
}

char *
uva2ka(pde_t *pgdir, char *addr)
{
  (void)pgdir;
  uptr i = (uptr)addr / PGSIZE;
  return i < 2 && perms[i] ? (char*)pages[i] : 0;
}

int
main(void)
{
  uchar buf[4] = {1, 2, 3, 4}, out[4] = {0};
  perms[0] = perms[1] = 2;
  CHECK(copyout(0, PGSIZE-2, buf, sizeof(buf)) == 0);
  CHECK(pages[0][PGSIZE-2] == 1 && pages[0][PGSIZE-1] == 2 && pages[1][0] == 3 && pages[1][1] == 4);
  CHECK(copyin(0, out, PGSIZE-2, sizeof(out)) == 0 && !memcmp(buf, out, sizeof(buf)));
  perms[1] = 1;
  buf[0] = 9;
  CHECK(copyout(0, PGSIZE-2, buf, sizeof(buf)) < 0 && pages[0][PGSIZE-2] == 1);
  CHECK(copyin(0, out, PGSIZE-2, sizeof(out)) == 0 && out[0] == 1);
  perms[1] = 0;
  out[0] = 8;
  CHECK(copyin(0, out, PGSIZE-2, sizeof(out)) < 0 && out[0] == 8);
  CHECK(copyout(0, PGSIZE-2, buf, sizeof(buf)) < 0 && pages[0][PGSIZE-2] == 1);
  CHECK(copyin(0, out, KERNBASE-1, 2) < 0);
  CHECK(copyout(0, KERNBASE, buf, 1) < 0);
  CHECK(copyin(0, out, ~0U, 1) < 0);
  CHECK(copyout(0, PGSIZE, buf, ~0U) < 0);
  CHECK(copyin(0, out, ~0U, 0) == 0 && copyout(0, ~0U, buf, 0) == 0);
  char text[4];
  perms[0] = perms[1] = 1;
  pages[0][PGSIZE-2] = 'a'; pages[0][PGSIZE-1] = 'b';
  pages[1][0] = 'c'; pages[1][1] = 0;
  CHECK(copyinstr(0, text, PGSIZE-2, sizeof(text)) == 3 && !memcmp(text, "abc", 4));
  CHECK(copyinstr(0, text, PGSIZE-2, 3) < 0);
  perms[1] = 0;
  CHECK(copyinstr(0, text, PGSIZE-2, sizeof(text)) < 0);
  pages[0][PGSIZE-1] = 0;
  CHECK(copyinstr(0, text, PGSIZE-2, sizeof(text)) == 1 && !memcmp(text, "a", 2));
  CHECK(copyinstr(0, text, PGSIZE-1, 1) == 0);
  CHECK(copyinstr(0, text, 0, sizeof(text)) < 0);
  CHECK(copyinstr(0, text, KERNBASE, sizeof(text)) < 0);
  CHECK(copyinstr(0, text, ~0U, sizeof(text)) < 0);
  CHECK(copyinstr(0, text, PGSIZE-1, 0) < 0);
  puts("usercopy cross page permissions missing pages range overflow and atomic failure tests passed");
  puts("checked string snapshot boundaries termination and missing pages tests passed");
  return 0;
}
