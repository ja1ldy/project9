/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "types.h"
#include "param.h"
#include "mmu.h"
#include "memlayout.h"
#include "filemap.h"
#include "exec_layout.h"

extern int puts(const char *);
extern void abort(void) __attribute__((noreturn));
#define CHECK(x) do { if(!(x)){ puts("exec layout failed at " #x); abort(); } } while(0)

int
main(void)
{
  uint limit = FILEMAP_BASE - (USTACKPAGES + 1) * PGSIZE;

  for(uint i = 0; i < EXEC_STACK_SLOTS; i++)
    CHECK(execstackgap(PGSIZE, i) == i * PGSIZE);
  for(uint i = 1; i <= EXEC_STACK_SLOTS; i++){
    uint gap = execstackgap(limit - i * PGSIZE, ~0U);
    CHECK(gap < i * PGSIZE && gap % PGSIZE == 0);
  }
  CHECK(!execstackgap(limit, ~0U));
  CHECK(!execstackgap(~0U, ~0U));
  CHECK(execguard(0) == EXEC_GUARD_FALLBACK);
  CHECK(execguard(255) == EXEC_GUARD_FALLBACK);
  CHECK(execguard(0x12345678) == 0x12345600);
  struct filemap maps[2] = {{0, 0}, {0, 0}};
  uint slots = (FB_USER - FILEMAP_BASE) / PGSIZE;
  CHECK(execmapfind(maps, 2, PGSIZE, 0) == FILEMAP_BASE);
  CHECK(execmapfind(maps, 2, PGSIZE, slots - 1) == FB_USER - PGSIZE);
  maps[0] = (struct filemap){FB_USER - 2 * PGSIZE, 2 * PGSIZE};
  CHECK(execmapfind(maps, 2, PGSIZE, slots - 1) == FILEMAP_BASE);
  maps[1] = (struct filemap){FILEMAP_BASE, PGSIZE};
  CHECK(execmapfind(maps, 2, PGSIZE, 0) == FILEMAP_BASE + PGSIZE);
  maps[1].length = FB_USER - FILEMAP_BASE - 2 * PGSIZE;
  CHECK(!execmapfind(maps, 2, PGSIZE, 0));
  CHECK(!execmapfind(maps, 2, 0, 0));
  puts("exec stack and mmap randomization boundaries collision fallback and canary derivation tests passed");
  return 0;
}
