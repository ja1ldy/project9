/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
/* emulate bios disk reads using synthetic sectors */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "loader.h"
#include "boothw.h"
#include "install.h"
#include "memlayout.h"

#define FIRST 2048U
static unsigned char low[0x60000], mbr[512];
static unsigned char *ram;
static struct boothw *hw;
static int fail_mbr, fail_data;
static uint reads, calls, max_transfer;
struct bios_regs __v86;

void *physical(uint addr)
{
  if(addr < sizeof(low))
    return low + addr;
  assert(addr >= INSTALL_RAM_BASE && addr < INSTALL_RAM_BASE + INSTALL_RAM_MAX);
  return ram + addr - INSTALL_RAM_BASE;
}

void bios(uint interrupt, uint ax, uint bx, uint dx)
{
  (void)interrupt; (void)bx; (void)dx;
  __v86.eax = ax;
  __v86.efl = 0;
}

void __v86int(void)
{
  const unsigned char *p = physical(__v86.esi);
  unsigned char *out;
  uint count, lba;
  if(__v86.eax != 0x4200)
    return;
  count = p[2] | (uint)p[3] << 8;
  lba = install_dword(p + 8);
  uint addr = ((uint)p[6] | (uint)p[7] << 8) * 16;
  assert(count && count <= 127 && (addr & 65535) + count*512 <= 65536);
  assert(addr == 0x8200 || addr == 0x40000);
  out = physical(addr);
  if(lba && count > max_transfer){ __v86.efl = BIOS_CARRY; return; }
  if((!lba && fail_mbr) || (lba && fail_data)){
    __v86.efl = BIOS_CARRY;
    return;
  }
  if(!lba){
    assert(count == 1);
    memcpy(out, mbr, 512);
  } else {
    assert(lba >= FIRST);
    reads += count;
    calls++;
    for(uint i = 0; i < count; i++)
      memset(out + i*512, (lba+i-FIRST) % 251, 512);
  }
}

void puts_screen(const char *s) { (void)s; }
void puts_serial(const char *s) { fputs(s, stdout); }

static void dword(unsigned char *p, uint n)
{
  for(uint i = 0; i < 4; i++)
    p[i] = n >> (8*i);
}

static void reset(uint mib, uint memend)
{
  memset(low, 0, sizeof(low));
  memset(mbr, 0, sizeof(mbr));
  hw = physical(BOOTHW_ADDR);
  hw->magic = BOOTHW_MAGIC;
  hw->memend = memend;
  mbr[444] = 0x50; mbr[445] = 0x39;
  mbr[446] = 0x80; mbr[450] = 0x83;
  mbr[510] = 0x55; mbr[511] = 0xaa;
  dword(mbr + 454, FIRST);
  dword(mbr + 458, mib*2048);
  fail_mbr = fail_data = reads = calls = 0;
  max_transfer = 127;
  low[0x413] = 0x80; low[0x414] = 2;
}

int main(void)
{
  ram = malloc(INSTALL_RAM_MAX);
  assert(ram);
  reset(512, PHYSTOP);
  assert(boot_root(0x80, BOOT_RAM) < 0 && !reads && !hw->ram_root_bytes);
  assert(boot_root(0x80, 0) == 0 && !reads && hw->root_sectors == 512*2048);
  reset(64, 16U*1024*1024);
  assert(boot_root(0x80, BOOT_LIVE) == 0 && !reads && !hw->ram_root_bytes && hw->live_media);
  reset(64, 79U*1024*1024);
  assert(boot_root(0x80, BOOT_RAM) < 0 && !reads && !hw->ram_root_bytes);
  reset(64, 80U*1024*1024);
  assert(boot_root(0x80, BOOT_RAM) == 0 && reads == 64*2048);
  assert(hw->ram_root_bytes == 64U*1024*1024 && hw->root_lba == FIRST);
  assert(ram[0] == 0 && ram[512] == 1);
  assert(ram[64U*1024*1024-1] == (64*2048-1)%251);
  reset(128, 143U*1024*1024);
  assert(boot_root(0x80, BOOT_RAM) < 0 && !reads && !hw->ram_root_bytes);
  reset(128, 144U*1024*1024);
  assert(boot_root(0x80, BOOT_RAM) == 0 && reads == 128*2048);
  assert(hw->ram_root_bytes == INSTALL_RAM_MAX && hw->root_lba == FIRST);
  assert(ram[0] == 0 && ram[512] == 1);
  assert(ram[INSTALL_RAM_MAX-1] == (128*2048-1)%251);
  assert(calls == (128*2048+126)/127);
  for(uint i = 0; i < 128*2048; i++){
    assert(ram[i*512] == i%251 && ram[i*512+511] == i%251);
  }
  const uint limits[] = {64, 32, 7};
  for(uint i = 0; i < sizeof(limits)/sizeof(limits[0]); i++){
    reset(32, PHYSTOP);
    max_transfer = limits[i];
    assert(boot_root(0x80, BOOT_RAM) == 0 && reads == 32*2048);
    assert(calls == (32*2048+max_transfer-1)/max_transfer);
    assert(ram[32*1024*1024-1] == (32*2048-1)%251);
  }
  reset(32, PHYSTOP);
  low[0x413] = 0; low[0x414] = 1;
  assert(boot_root(0x80, BOOT_RAM) == 0 && calls == (32*2048+6)/7);
  puts("RAM copy batching and BIOS fallback passed");
  reset(129, PHYSTOP);
  assert(boot_root(0x80, BOOT_RAM) < 0 && !reads && !hw->ram_root_bytes);
  reset(32, PHYSTOP);
  fail_data = 1;
  assert(boot_root(0x80, BOOT_RAM) < 0 && !hw->ram_root_bytes);
  reset(32, PHYSTOP);
  fail_mbr = 1;
  assert(boot_root(0x80, 0) < 0 && !hw->root_sectors);
  reset(32, PHYSTOP);
  mbr[450] = 0;
  assert(boot_root(0x80, 0) < 0);
  memset(mbr, 0, sizeof(mbr));
  assert(boot_root(0x80, 0) == 0 && !hw->root_sectors);
  assert(boot_root(0x80, BOOT_RAM) < 0);
  free(ram);
  puts("BOOT ROOT HOST TESTS PASSED");
  return 0;
}
