/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include "types.h"
#include "pci.h"
#include "gm45.h"
#include "devices.h"
#include "spinlock.h"
#include "p9abi.h"

extern int puts(const char *);
extern void abort(void) __attribute__((noreturn));
#define CHECK(x) do { if(!(x)){ puts("gm45 check failed: " #x); abort(); } } while(0)

uint physlimit = 0x20000000U;
static uint config[64];
static uint registers[0x12000 / 4];
static uint reads, maps, mapping_failed, ddc_maps, lbpc_writes, lbpc_fail;
static struct pci_device gpu = {0x80001000U, 0x2a428086U, 0x030000};
#define REG(offset) registers[((offset) - 0x60000) / 4]
#define FB 0xc0100000U

uint
pciread(const struct pci_device *d, uint offset)
{
  CHECK(d->address == gpu.address && d->id == gpu.id && offset < sizeof(config) && !(offset & 3));
  reads++;
  return config[offset / 4];
}

int
pci_update8(const struct pci_device *d, uint offset, uchar old, uchar value)
{
  CHECK(d->address == gpu.address && d->id == gpu.id && offset == 0xf4);
  if(lbpc_fail || config[0] != d->id || (config[offset/4] & 255U) != old)
    return -1;
  config[offset/4] = (config[offset/4] & ~255U) | value;
  lbpc_writes++;
  return 0;
}

void *
iomap(uint pa, uint len)
{
  if(pa == 0xd0005100U && len == 0x24){
    ddc_maps++;
    return 0;
  }
  CHECK(pa == 0xd0060000U && len == sizeof(registers));
  maps++;
  return mapping_failed ? 0 : registers;
}

void
cprintf(char *fmt, ...)
{
  (void)fmt;
}

void
initlock(struct spinlock *lock, char *name)
{
  lock->name = name;
  lock->locked = 0;
}

void
acquire(struct spinlock *lock)
{
  CHECK(!lock->locked);
  lock->locked = 1;
}

void
release(struct spinlock *lock)
{
  CHECK(lock->locked);
  lock->locked = 0;
}

void
lapicdelay(uint us)
{
  CHECK(us == 10);
}

static void
reset(void)
{
  for(uint i = 0; i < sizeof(config)/4; i++)
    config[i] = 0;
  for(uint i = 0; i < sizeof(registers)/4; i++)
    registers[i] = 0;
  reads = maps = mapping_failed = ddc_maps = lbpc_writes = lbpc_fail = 0;
  gpu = (struct pci_device){0x80001000U, 0x2a428086U, 0x030000};
  config[0] = gpu.id;
  config[4/4] = 2;
  config[0x10/4] = 0xd0000004U;
  config[0x18/4] = 0xc000000cU;
  config[0x60/4] = 2U << 16;
  REG(0x70180) = 0x98000000U;
  REG(0x70008) = 0xc0000000U;
  REG(0x6001c) = 1023U << 16 | 767U;
  REG(0x70188) = 4096;
  REG(0x7019c) = REG(0x701ac) = 0x100000;
}

static int
probe(void)
{
  return gm45scanout(&gpu, FB, 1024, 768, 4096);
}

struct mockbus {
  struct fbedid input;
  uint select, owned, busy, failure, words, commands, delays, releases, resets;
};

static struct mockbus mock;

static uint
busread(void *cookie, uint reg)
{
  struct mockbus *b = cookie;
  if(reg == 0)
    return b->select;
  if(reg == 32)
    return 0;
  if(reg == 8){
    uint old = b->owned;
    b->owned = 1;
    if(!b->busy)
      return old << 15;
    if(b->failure == 1)
      return 1U << 10;
    if(b->failure == 2 || b->failure == 3)
      return 1U << 9;
    return (1U << 9) | (b->words == 32 ? 1U << 14 : 1U << 11);
  }
  CHECK(reg == 12 && b->words < 32);
  uint word = 0;
  for(uint i = 0; i < 4; i++)
    word |= (uint)b->input.bytes[b->words * 4 + i] << (i * 8);
  b->words++;
  return word;
}

static void
buswrite(void *cookie, uint reg, uint value)
{
  struct mockbus *b = cookie;
  if(reg == 0){
    b->select = value;
    return;
  }
  if(reg == 8){
    CHECK(value == (1U << 15));
    b->owned = 0;
    b->releases++;
    return;
  }
  CHECK(reg == 4);
  if(value == ((1U << 30) | (3U << 25) | (128U << 16) | 0xa1U)){
    CHECK(b->select == 3 && b->owned && !b->busy);
    b->busy = 1;
    b->commands++;
  } else if(value == ((1U << 30) | (4U << 25))){
    if(b->failure != 3 && b->failure != 4)
      b->busy = 0;
    b->commands++;
  } else if(value == (1U << 31)){
    b->busy = 0;
    b->resets++;
  } else
    CHECK(value == 0);
}

static void
busdelay(uint us)
{
  CHECK(us == 10 && mock.delays < 3000);
  mock.delays++;
}

static void
mockreset(void)
{
  mock = (struct mockbus){0};
  mock.select = 0x100;
  uchar *b = mock.input.bytes;
  for(uint i = 1; i < 7; i++)
    b[i] = 255;
  b[18] = 1;
  b[19] = 3;
  b[20] = 128;
  b[24] = 2;
  b[54] = 1;
  b[56] = 0x56;
  b[58] = 0x50;
  b[59] = 0;
  b[61] = 0x30;
  uint sum = 0;
  for(uint i = 0; i < 127; i++)
    sum += b[i];
  b[127] = -sum;
}

static void
paneltests(void)
{
  struct fbpanel info;
  struct fbedid edid;
  struct gm45io bus = {&mock, busread, buswrite, busdelay};

  mockreset(); CHECK(gm45edidvalid(&mock.input));
  CHECK(gm45readedid(&bus, &edid) == 0 && gm45edidvalid(&edid));
  CHECK(mock.words == 32 && mock.commands == 2 && mock.releases == 1 && !mock.owned && mock.select == 0x100);
  mockreset(); mock.input.bytes[127]++; CHECK(!gm45edidvalid(&mock.input));
  CHECK(gm45readedid(&bus, &edid) < 0 && mock.resets == 1 && mock.releases == 1 && gm45edidvalid(&edid));
  mockreset(); mock.owned = 1; CHECK(gm45readedid(&bus, &edid) < 0 && !mock.commands && !mock.releases);
  mockreset(); mock.busy = 1; mock.failure = 2; CHECK(gm45readedid(&bus, &edid) < 0 && !mock.commands && mock.releases == 1);
  mockreset(); mock.failure = 1; CHECK(gm45readedid(&bus, &edid) < 0 && !mock.words && mock.resets == 1);
  mockreset(); mock.failure = 2; CHECK(gm45readedid(&bus, &edid) < 0 && mock.delays == 1000 && mock.resets == 1);
  mockreset(); mock.failure = 4; CHECK(gm45readedid(&bus, &edid) < 0 && mock.delays == 1000 && mock.resets == 1);
  reset(); CHECK(probe()); CHECK(gm45getpanel(&info) == 0 && !info.flags && !ddc_maps);
  CHECK(gm45getedid(&edid) == -P9_ENOTTY && gm45brightness(50) == -P9_ENOTTY);
  reset(); REG(0x61180) = 0x80000300U; REG(0x61200) = 0xc0000008U;
  REG(0x60000) = 1600U << 16 | 1365U; REG(0x6000c) = 800U << 16 | 767U;
  REG(0x61250) = 0x80000000U; REG(0x61254) = 1000U << 16 | 750U;
  CHECK(probe() && ddc_maps == 1);
  CHECK(gm45getpanel(&info) == 0 && info.flags == (FB_PANEL_LVDS | FB_PANEL_ON | FB_PANEL_PWM));
  CHECK(info.width == 1366 && info.height == 768 && info.duty == 750 && info.period == 1000);
  CHECK(gm45brightness(50) == 0 && REG(0x61254) == (1000U << 16 | 500U));
  CHECK(gm45brightness(20) == 0 && REG(0x61254) == (1000U << 16 | 200U));
  CHECK(gm45brightness(100) == 0 && REG(0x61254) == (1000U << 16 | 1000U));
  CHECK(gm45brightness(19) == -P9_EINVAL && gm45brightness(101) == -P9_EINVAL && REG(0x61254) == (1000U << 16 | 1000U));
  REG(0x61250) |= 1U << 30;
  CHECK(gm45getpanel(&info) == 0 && (info.flags & FB_PANEL_COMBINATION));
  config[0xf4/4] = 0x123456ffU;
  CHECK(gm45getpanel(&info) == 0 && (info.flags & FB_PANEL_LBPC));
  CHECK(((info.flags & FB_PANEL_LBPC_MASK) >> FB_PANEL_LBPC_SHIFT) == 255);
  CHECK(gm45brightness(75) == 0 && config[0xf4/4] == 0x123456c0U);
  CHECK(gm45brightness(50) == 0 && config[0xf4/4] == 0x12345680U);
  CHECK(gm45brightness(20) == 0 && config[0xf4/4] == 0x12345633U);
  CHECK(gm45brightness(100) == 0 && config[0xf4/4] == 0x123456ffU);
  CHECK(REG(0x61254) == (1000U << 16 | 1000U) && lbpc_writes == 4);
  lbpc_fail = 1;
  CHECK(gm45brightness(50) == -P9_EIO && lbpc_writes == 4);
  lbpc_fail = 0;
  REG(0x61254) = 1000U << 16 | 999U;
  CHECK(gm45brightness(50) == -P9_ENOTTY && lbpc_writes == 4);
  REG(0x61254) = 1000U << 16 | 1000U;
  REG(0x61250) |= 1U << 28;
  CHECK(gm45brightness(50) == -P9_ENOTTY && lbpc_writes == 4);
  REG(0x61250) &= ~(1U << 28);
  config[0] = ~0U;
  CHECK(gm45brightness(50) == -P9_ENOTTY && lbpc_writes == 4);
  config[0] = gpu.id;
  REG(0x61250) = 0x90000000U;
  CHECK(gm45getpanel(&info) == 0 && (info.flags & FB_PANEL_ACTIVE_LOW));
  CHECK(gm45brightness(50) == 0 && REG(0x61254) == (1000U << 16 | 500U) && REG(0x61250) == 0x90000000U);
  REG(0x61250) = 0xa0000000U; CHECK(gm45brightness(50) == -P9_ENOTTY);
  REG(0x61250) = 0x82000000U; CHECK(gm45brightness(50) == -P9_ENOTTY);
  REG(0x61250) = 0x80000000U; REG(0x61254) = 0; CHECK(gm45brightness(50) == -P9_ENOTTY);
  REG(0x61254) = 1000U << 16 | 1001U; CHECK(gm45brightness(50) == -P9_ENOTTY);
  REG(0x61254) = 1000U << 16 | 700U; REG(0x61200) = 0xd0000000U;
  CHECK(gm45brightness(50) == -P9_ENOTTY);
  REG(0x61200) = 0xc0000008U; REG(0x61180) |= 1U << 30;
  CHECK(gm45getpanel(&info) == 0 && !info.flags && gm45brightness(50) == -P9_ENOTTY);
  reset(); REG(0x70180) = 0; REG(0x71180) = 0x99000000U;
  REG(0x71008) = 0xc0000000U; REG(0x6101c) = 1023U << 16 | 767U;
  REG(0x71188) = 4096; REG(0x7119c) = REG(0x711ac) = 0x100000;
  REG(0x61180) = 0xc0000300U; REG(0x61200) = 0xc0000008U;
  REG(0x61000) = 1600U << 16 | 1365U; REG(0x6100c) = 800U << 16 | 767U;
  REG(0x61250) = 0xa0000000U; REG(0x61254) = 999U << 16 | 800U;
  CHECK(probe() && ddc_maps == 1);
  CHECK(gm45getpanel(&info) == 0 && info.width == 1366 && info.height == 768 && (info.flags & FB_PANEL_PWM));
  CHECK(gm45brightness(50) == 0 && REG(0x61254) == (999U << 16 | 500U));
  REG(0x61250) = 0xe0000000U; REG(0x61254) = 7813U << 16 | 7813U;
  config[0xf4/4] = 0xabcd12ffU;
  CHECK(gm45getpanel(&info) == 0 && (info.flags & FB_PANEL_LBPC));
  CHECK(gm45brightness(75) == 0 && config[0xf4/4] == 0xabcd12c0U);
  CHECK(REG(0x61254) == (7813U << 16 | 7813U) && REG(0x61250) == 0xe0000000U);
  REG(0x61200) = 0xd0000000U;
  CHECK(gm45brightness(50) == -P9_ENOTTY && config[0xf4/4] == 0xabcd12c0U);
  puts("gm45 panel ddc ownership checksum timeout pwm bounds and legacy brightness tests passed");
}

int
main(void)
{
  struct fbscanout info;
  CHECK(gm45getscanout(&info) < 0);
  reset(); CHECK(probe() && maps == 1);
  REG(0x70040) = 123;
  CHECK(gm45getscanout(&info) == 0 && info.plane == 0 && info.pipe == 0 && info.frame == 123);
  REG(0x70040)++;
  CHECK(gm45getscanout(&info) == 0 && info.frame == 124);
  reset(); REG(0x70180) = 0; REG(0x71180) = 0x99000000U;
  REG(0x71008) = 0xc0000000U; REG(0x6101c) = 1023U << 16 | 767U;
  REG(0x71188) = 4096; REG(0x7119c) = REG(0x711ac) = 0x100000;
  CHECK(probe());
  REG(0x71040) = 987;
  CHECK(gm45getscanout(&info) == 0 && info.plane == 1 && info.pipe == 1 && info.frame == 987);
  reset(); REG(0x70180) = 0; REG(0x71180) = 0x99000000U;
  REG(0x71008) = 0xc0000000U; REG(0x6101c) = 1365U << 16 | 767U;
  REG(0x71188) = 5504; REG(0x7119c) = REG(0x711ac) = 0x100000;
  CHECK(gm45scanout(&gpu, FB, 1366, 768, 5504));
  CHECK(gm45getscanout(&info) == 0 && info.plane == 1 && info.pipe == 1);
  CHECK(!gm45scanout(&gpu, FB, 1366, 768, 4096));
  CHECK(!gm45scanout(&gpu, FB, 1366, 768, 5464));
  CHECK(!gm45scanout(&gpu, FB, 1360, 768, 5504));
  REG(0x6101c) = 1023U << 16 | 767U;
  CHECK(!gm45scanout(&gpu, FB, 1366, 768, 5504));
  reset(); gpu.id = 0x2a438086U; CHECK(!probe() && !reads && !maps && gm45getscanout(&info) < 0);
  reset(); gpu.address++; CHECK(!probe() && !reads && !maps);
  reset(); gpu.class = 0x038000; CHECK(!probe() && !reads && !maps);
  reset(); config[1] = 0; CHECK(!probe() && !maps);
  reset(); config[0x14/4] = 1; CHECK(!probe() && !maps);
  reset(); config[0x1c/4] = 1; CHECK(!probe() && !maps);
  reset(); config[0x10/4] |= 1; CHECK(!probe() && !maps);
  reset(); config[0x10/4] = 0x10000004; CHECK(!probe() && !maps);
  reset(); config[0x10/4] = 0xffc00004; CHECK(!probe() && !maps);
  reset(); config[0x10/4] = 0xc0000004; CHECK(!probe() && !maps);
  reset(); config[0x10/4] = 0xd0100004; CHECK(!probe() && !maps);
  reset(); config[0x60/4] = 4U << 16; CHECK(!probe() && !maps);
  reset(); config[0x18/4] = 0xc800000c; CHECK(!probe() && !maps);
  reset(); CHECK(!gm45scanout(&gpu, 0xcff00000U, 1024, 768, 4096) && !maps);
  reset(); CHECK(!gm45scanout(&gpu, FB + 1, 1024, 768, 4096) && !maps);
  reset(); CHECK(!gm45scanout(&gpu, FB, 1025, 768, 4096) && !maps);
  reset(); CHECK(!gm45scanout(&gpu, FB, 1024, 768, 4092) && !maps);
  reset(); mapping_failed = 1; CHECK(!probe() && maps == 1);
  reset(); REG(0x70180) |= 1U << 10; CHECK(!probe());
  reset(); REG(0x70180) |= 1U << 15; CHECK(!probe());
  reset(); REG(0x70180) |= 1U << 20; CHECK(!probe());
  reset(); REG(0x70180) ^= 1U << 26; CHECK(!probe());
  reset(); REG(0x70180) |= 2U << 24; CHECK(!probe());
  reset(); REG(0x70008) = 0x80000000U; CHECK(!probe());
  reset(); REG(0x70008) = ~0U; CHECK(!probe());
  reset(); REG(0x6001c)++; CHECK(!probe());
  reset(); REG(0x70188) += 64; CHECK(!probe());
  reset(); REG(0x70184) = 4096; CHECK(!probe());
  reset(); REG(0x7019c) = 0; CHECK(!probe());
  reset(); REG(0x701ac) = 0; CHECK(!probe());
  reset(); REG(0x70180) = ~0U; CHECK(!probe());
  puts("gm45 pci bounds active plane format stride and scanout fallback tests passed");
  paneltests();
  return 0;
}
