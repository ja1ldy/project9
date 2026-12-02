/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "types.h"
#include "param.h"
#include "mmu.h"
#include "memlayout.h"
#include "filemap.h"
#include "exec_layout.h"
#include "elf.h"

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
  struct proghdr ph = {ELF_PROG_LOAD, 64, 0x10000000, 0, 16, PGSIZE,
                       ELF_PROG_FLAG_READ | ELF_PROG_FLAG_EXEC, 1};
  CHECK(execsegmentvalid(&ph, 0, 80));
  CHECK(execsegmentvalid(&ph, PGSIZE, 80));
  CHECK(!execsegmentvalid(&ph, ph.vaddr+1, 80));
  CHECK(!execsegmentvalid(&ph, 0, 79));
  ph.flags |= ELF_PROG_FLAG_WRITE;
  CHECK(!execsegmentvalid(&ph, 0, 80));
  ph.flags &= ~ELF_PROG_FLAG_EXEC;
  CHECK(execsegmentvalid(&ph, 0, 80));
  ph.vaddr++;
  CHECK(!execsegmentvalid(&ph, 0, 80));
  ph.vaddr = FILEMAP_BASE-PGSIZE;
  CHECK(!execsegmentvalid(&ph, 0, 80));
  ph.memsz = PGSIZE-1;
  CHECK(execsegmentvalid(&ph, 0, 80));
  ph.memsz = ~0U;
  CHECK(!execsegmentvalid(&ph, 0, 80));
  ph.memsz = 15;
  CHECK(!execsegmentvalid(&ph, 0, 80));
  ph.memsz = ph.filesz = 0;
  CHECK(execsegmentvalid(&ph, 0, 80));
  ph.memsz = 1;
  ph.off = ~0U;
  CHECK(!execsegmentvalid(&ph, 0, 80));
  puts("ELF segment permissions sparse layout alignment range and overflow tests passed");
  puts("exec stack and mmap randomization boundaries collision fallback and canary derivation tests passed");
  return 0;
}
