/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include "../drivers/graphics/intel/gm45.c"
extern int puts(const char *);
extern void abort(void) __attribute__((noreturn));
#define CHECK(x) do { if(!(x)){ puts("gm45 native check failed: " #x); abort(); } } while(0)

uint physlimit = 0x20000000U;
pde_t *kpgdir;
static uint display[0x12000/4], clockregs[0x1000/4], core[0x2000/4], sprites[0x2000/4];
static uint gtt[32768], bsdregs[0x1000/4];
static char pages[GM45_NATIVE_PAGES][4096] __attribute__((aligned(4096)));
static uint allocated, allocations, frees, limit, mapfail, mapcalls, failflip, delays, changegtt;
static uint ggc, mirror, bsm, tolud, hostid, logcalls;
static uint original_fb = 0xc0100000U;
#define R(reg) display[((reg)-0x60000U)/4]
#define C(reg) clockregs[((reg)-0x6000U)/4]

uint
pciread(const struct pci_device *d, uint offset)
{
  if(d->address == 0x80000000U){
    if(offset == 0)
      return hostid;
    if(offset == PCI_GGC)
      return ggc << 16;
    CHECK(offset == PCI_TOLUD);
    return tolud;
  }
  CHECK(d->id == GM45_ID);
  if(offset == 0)
    return d->id;
  if(offset == PCI_GGC)
    return mirror << 16;
  if(offset == PCI_BSM)
    return bsm;
  CHECK(offset == PCI_LBPC);
  return 255;
}

void
cprintf(char *fmt, ...)
{
  (void)fmt;
  logcalls++;
}

void *
iomap(uint pa, uint len)
{
  if(pa == 0xd0002000U && len == sizeof(core))
    return core;
  if(pa == 0xd0004000U && len == sizeof(bsdregs))
    return bsdregs;
  /* the legacy overlay debug page must not be mapped on gm45 */
  CHECK(pa != 0xd0030000U);
  if(pa == 0xd0006000U && len == sizeof(clockregs))
    return clockregs;
  if(pa == 0xd0072000U && len == sizeof(sprites))
    return sprites;
  CHECK(pa == 0xd0200000U && len == sizeof(gtt));
  return gtt;
}

int
freemem(void)
{
  return 64*1024*1024;
}

char *
kalloc(void)
{
  if(allocated >= limit)
    return 0;
  allocations++;
  return pages[allocated++];
}

void
kfree(char *p)
{
  CHECK(allocated && p == pages[allocated-1]);
  /* no aperture mapping may survive after the page returns to the allocator */
  for(uint i = 1025; i < NELEM(gtt); i++)
    CHECK(gtt[i] != (V2P(p) | 1U));
  allocated--;
  frees++;
}

void
panic(const char *why)
{
  puts(why);
  abort();
}

int
mappages(pde_t *pgdir, void *va, uint size, uint pa, int perm)
{
  CHECK(pgdir == kpgdir && (uptr)va == FB_NATIVE_VIRT && size == GM45_NATIVE_BYTES);
  CHECK(!(pa & 0x1ffffU) && pa > original_fb && pa+size < 0xc8000000U);
  CHECK(perm == (PTE_W | PTE_PCD | PTE_PWT));
  mapcalls++;
  if(changegtt)
    gtt[31712] ^= 0x1000U;
  return mapfail ? -1 : 0;
}

void
lapicdelay(uint us)
{
  CHECK(us == 200 || us == 1000);
  CHECK(++delays < 20000);
  R(PANEL_STATUS) = (R(PANEL_CONTROL) & 1) ? 0xc0000000U : 0;
  if(R(0x71008) & PORT_ON){
    R(0x71008) |= 1U << 30;
    R(0x71040)++;
    if(R(0x71180) & PORT_ON && !(failflip && R(0x6101c) == (1365U << 16 | 767U)))
      R(0x711ac) = R(0x7119c);
  }
}

static void
reset(void)
{
  memset(display, 0, sizeof(display));
  memset(clockregs, 0, sizeof(clockregs));
  memset(core, 0, sizeof(core));
  memset(sprites, 0, sizeof(sprites));
  memset(gtt, 0, sizeof(gtt));
  memset(bsdregs, 0, sizeof(bsdregs));
  memset(&native_ggtt, 0, sizeof(native_ggtt));
  native_scanout = 0;
  memset(&panel_edid, 0, sizeof(panel_edid));
  memset(pages, 0xa5, sizeof(pages));
  allocated = allocations = frees = mapfail = mapcalls = failflip = delays = 0;
  logcalls = changegtt = 0;
  limit = GM45_NATIVE_PAGES;
  active_regs = display;
  active_plane = active_pipe = 1;
  active_mmio = 0xd0000000U;
  active_aperture = 0xc0000000U;
  active_size = 128U << 20;
  active_gpu = (struct pci_device){0x80001000U, GM45_ID, 0x030000};
  edid_valid = 1;
  for(uint i = 1; i < 7; i++)
    panel_edid.bytes[i] = 255;
  panel_edid.bytes[18] = 1;
  panel_edid.bytes[19] = 3;
  panel_edid.bytes[20] = 128;
  panel_edid.bytes[24] = 2;
  panel_edid.bytes[54] = 1;
  panel_edid.bytes[56] = 0x56;
  panel_edid.bytes[58] = 0x50;
  panel_edid.bytes[61] = 0x30;
  uint sum = 0;
  for(uint i = 0; i < 127; i++)
    sum += panel_edid.bytes[i];
  panel_edid.bytes[127] = -sum;
  CHECK(gm45edidvalid(&panel_edid));
  R(0x61000) = 1600U << 16 | 1365U;
  R(0x6100c) = 800U << 16 | 767U;
  R(0x6101c) = 1023U << 16 | 767U;
  R(0x71008) = 0xc0000000U;
  R(0x71040) = 7;
  R(0x71180) = 0x99000000U;
  R(0x71188) = 4096;
  R(0x7119c) = R(0x711ac) = 0x100000U;
  R(0x71400) = PORT_ON;
  R(LVDS) = 0xc0000300U;
  R(PANEL_STATUS) = 0xc0000000U;
  R(PANEL_CONTROL) = 1;
  R(PFIT_CONTROL) = 0xa0000000U;
  R(PWM_CONTROL2) = 0xe0000000U;
  R(PWM_CONTROL) = 7813U << 16 | 7813U;
  C(PLL_A+4) = 0x98000000U;
  hostid = GM45_HOST_ID;
  ggc = mirror = 0x150U;
  bsm = 0x31000000U;
  tolud = 0x3300U;
  core[(GTT_CONTROL-0x2000)/4] = 0x30f00006U;
  for(uint i = 256; i < 1024; i++)
    gtt[i] = (0x31000000U + (i-256)*4096U) | 1;
}

static void
linearreset(void)
{
  reset();
  ggc = mirror = 0x380;
  bsm = 0xb8000000U;
  tolud = 0xc000;
  core[(GTT_CONTROL-0x2000)/4] = 0;
  R(0x7119c) = R(0x711ac) = 0;
  for(uint i = 0; i < NELEM(gtt); i++)
    gtt[i] = (bsm+i*4096U) | 1U;
}

static void
linearoriginal(void)
{
  CHECK(R(0x6101c) == (1023U << 16 | 767U) && R(0x71188) == 4096);
  CHECK(!R(0x7119c) && !R(0x711ac));
  CHECK(R(0x71180) == 0x99000000U && R(0x71008) == 0xc0000000U);
  CHECK(R(LVDS) == 0xc0000300U && R(PFIT_CONTROL) == 0xa0000000U);
  CHECK(R(PANEL_CONTROL) == 1 && R(PANEL_STATUS) == 0xc0000000U);
  CHECK(C(PLL_A+4) == 0x98000000U);
  CHECK(R(PWM_CONTROL2) == 0xe0000000U && R(PWM_CONTROL) == (7813U << 16 | 7813U));
  CHECK(!allocated && allocations == frees && !logcalls && !native_scanout);
  for(uint i = 0; i < GM45_GGTT_OBJECTS; i++)
    CHECK(native_ggtt.objects[i].state == GGTT_FREE && !native_ggtt.objects[i].id);
  for(uint i = 0; i < NELEM(gtt); i++)
    CHECK(gtt[i] == ((bsm+i*4096U) | 1U));
}

static void
original(void)
{
  CHECK(R(0x6101c) == (1023U << 16 | 767U) && R(0x71188) == 4096);
  CHECK(R(0x7119c) == 0x100000U && R(0x711ac) == 0x100000U);
  CHECK(R(0x71180) == 0x99000000U && R(0x71008) == 0xc0000000U);
  CHECK(R(LVDS) == 0xc0000300U && R(PFIT_CONTROL) == 0xa0000000U);
  CHECK(R(PANEL_CONTROL) == 1 && R(PANEL_STATUS) == 0xc0000000U);
  CHECK(C(PLL_A+4) == 0x98000000U);
  CHECK(R(PWM_CONTROL2) == 0xe0000000U && R(PWM_CONTROL) == (7813U << 16 | 7813U));
  CHECK(!allocated && allocations == frees && !logcalls && !native_scanout);
  for(uint i = 0; i < GM45_GGTT_OBJECTS; i++)
    CHECK(native_ggtt.objects[i].state == GGTT_FREE && !native_ggtt.objects[i].id);
  for(uint i = 256; i < 1024; i++)
    CHECK(gtt[i] == ((0x31000000U + (i-256)*4096U) | 1));
}

int
main(void)
{
  uint pa = 0, index;
  reset(); edid_valid = 0;
  CHECK(gm45native(original_fb, &pa) && !pa && !allocations); original();
  reset(); R(0x70008) = PORT_ON;
  CHECK(gm45native(original_fb, &pa) && !pa && !allocations); original();
  reset(); core[(RING_CONTROL-0x2000)/4] = 1;
  CHECK(gm45native(original_fb, &pa) && !pa && !allocations); original();
  reset(); core[(GTT_CONTROL-0x2000)/4] = 0x10000005U;
  CHECK(gm45native(original_fb, &pa) && !pa && !allocations); original();
  reset(); hostid = ~0U;
  CHECK(gm45native(original_fb, &pa) && !pa && !allocations); original();
  reset(); mirror ^= 0x100;
  CHECK(gm45native(original_fb, &pa) && !pa && !allocations); original();
  reset(); ggc = mirror = 0x50;
  CHECK(gm45native(original_fb, &pa) && !pa && !allocations); original();
  reset(); ggc = mirror = 0x950;
  CHECK(gm45native(original_fb, &pa) && !pa && !allocations); original();
  reset(); ggc = mirror = 0x152;
  CHECK(gm45native(original_fb, &pa) && !pa && !allocations); original();
  reset(); ggc = mirror = 0x130;
  CHECK(gm45native(original_fb, &pa) && !pa && !allocations); original();
  reset(); tolud = 0xffffU;
  CHECK(gm45native(original_fb, &pa) && !pa && !allocations); original();
  reset(); bsm += 0x100000;
  CHECK(gm45native(original_fb, &pa) && !pa && !allocations); original();
  reset(); physlimit = 0x30f01000U;
  CHECK(gm45native(original_fb, &pa) && !pa && !allocations); original();
  physlimit = 0x20000000U;
  reset(); core[(GTT_CONTROL-0x2000)/4] = 8;
  CHECK(gm45native(original_fb, &pa) && !pa && !allocations); original();
  reset(); core[(GTT_CONTROL-0x2000)/4] = 12;
  CHECK(gm45native(original_fb, &pa) && !pa && !allocations); original();
  reset(); core[(GTT_CONTROL-0x2000)/4] = 0x10;
  CHECK(gm45native(original_fb, &pa) && !pa && !allocations); original();
  reset(); active_size = 256U << 20;
  core[(GTT_CONTROL-0x2000)/4] = 4;
  CHECK(gm45native(original_fb, &pa) && !pa && !allocations); original();
  reset(); gtt[256] = 0x30000001U;
  CHECK(gm45native(original_fb, &pa) && !pa && !allocations);
  gtt[256] = 0x31000001U; original();
  reset(); gtt[256] = 0x33000001U;
  CHECK(gm45native(original_fb, &pa) && !pa && !allocations);
  gtt[256] = 0x31000001U; original();
  reset(); for(uint i = 1024; i < NELEM(gtt); i++) gtt[i] = 1;
  CHECK(gm45native(original_fb, &pa) && !pa && !allocations); original();
  CHECK(native_diag.no_space && native_diag.outside == 31743 &&
        native_diag.repeated == 31743 && native_diag.max_repeat == 31743);
  gm45nativeinfo();
  CHECK(logcalls == 5);
  linearreset(); tolud = 0xc800;
  CHECK(gm45native(active_aperture, &pa) && !pa && !allocations && !mapcalls);
  CHECK(!native_diag.reservation); linearoriginal();
  linearreset(); core[(RING_HEAD-0x2000)/4] = 8;
  CHECK(gm45native(active_aperture, &pa) && !pa && !allocations && !mapcalls);
  CHECK(!native_diag.takeover); linearoriginal();
  linearreset(); bsdregs[(RING_CONTROL-0x2000)/4] = 1;
  CHECK(gm45native(active_aperture, &pa) && !pa && !allocations && !mapcalls);
  CHECK(!native_diag.takeover); linearoriginal();
  linearreset(); sprites[0x180/4] = PORT_ON;
  CHECK(gm45native(active_aperture, &pa) && !pa && !allocations && !mapcalls);
  CHECK(!native_diag.takeover); linearoriginal();
  linearreset(); active_gpu.id = 0x2a028086U;
  CHECK(gm45native(active_aperture, &pa) && !pa && !allocations && !mapcalls);
  CHECK(!native_diag.takeover); linearoriginal();
  linearreset();
  for(uint i = 1024; i < NELEM(gtt); i += 1024)
    gtt[i] ^= 0x1000U;
  CHECK(gm45native(active_aperture, &pa) && !pa && !allocations && !mapcalls);
  CHECK(!native_diag.takeover);
  for(uint i = 1024; i < NELEM(gtt); i += 1024)
    gtt[i] ^= 0x1000U;
  linearoriginal();
  linearreset(); gtt[0] ^= 0x1000U;
  gtt[768] = 0xb8000001U;
  gtt[32767] = 0x31fff001U;
  gtt[1000] ^= 0x1000U;
  CHECK(!gm45native(active_aperture, &pa) && pa && allocated == GM45_NATIVE_PAGES);
  CHECK(native_diag.takeover_start == 31712);
  CHECK(gtt[0] == (bsm | 0x1001U) && gtt[768] == 0xb8000001U &&
        gtt[32767] == 0x31fff001U &&
        gtt[1000] == (((bsm+1000U*4096U) | 1U) ^ 0x1000U));
  pa = 0;
  linearreset(); gtt[32767] = 0x31fff001U; failflip = 1;
  CHECK(gm45native(active_aperture, &pa) && !pa && allocations == GM45_NATIVE_PAGES);
  CHECK(native_diag.takeover && gtt[32767] == 0x31fff001U);
  gtt[32767] = (bsm+32767U*4096U) | 1U; linearoriginal();
  linearreset(); gtt[32000] ^= 0x1000U;
  CHECK(!gm45native(active_aperture, &pa) && pa && allocated == GM45_NATIVE_PAGES);
  CHECK(native_diag.takeover_start == 30944 &&
        gtt[32000] == (((bsm+32000U*4096U) | 1U) ^ 0x1000U));
  pa = 0;
  linearreset(); core[(FENCE_BASE-0x2000)/4] = 31712U*4096U | 1U;
  core[(FENCE_BASE-0x2000)/4+1] = 32767U*4096U;
  CHECK(!gm45native(active_aperture, &pa) && pa && allocated == GM45_NATIVE_PAGES);
  CHECK(native_diag.takeover_start == 30656);
  CHECK(gtt[31712] == ((bsm+31712U*4096U) | 1U));
  pa = 0;
  linearreset(); limit = 17;
  CHECK(gm45native(active_aperture, &pa) && !pa && allocations == 17 && !mapcalls);
  CHECK(!native_diag.takeover); linearoriginal();
  linearreset(); mapfail = 1;
  CHECK(gm45native(active_aperture, &pa) && !pa && allocations == GM45_NATIVE_PAGES && mapcalls == 1);
  CHECK(!native_diag.takeover); linearoriginal();
  linearreset(); changegtt = 1;
  CHECK(gm45native(active_aperture, &pa) && !pa && allocations == GM45_NATIVE_PAGES && mapcalls == 1);
  CHECK(!native_diag.takeover && gtt[31712] == (((bsm+31712U*4096U) | 1U) ^ 0x1000U));
  gtt[31712] ^= 0x1000U; linearoriginal();
  linearreset(); failflip = 1;
  CHECK(gm45native(active_aperture, &pa) && !pa && allocations == GM45_NATIVE_PAGES && mapcalls == 1);
  CHECK(native_diag.takeover); linearoriginal();
  linearreset(); gtt[32767] = 0xffffffedU; physlimit = 0x7c000000U;
  CHECK(!gm45native(active_aperture, &pa) && pa && allocated == GM45_NATIVE_PAGES && !frees);
  CHECK(native_diag.limit == 0x7c000000U);
  physlimit = 0x20000000U;
  index = (pa-active_aperture)/4096;
  CHECK(index == 31712 && native_diag.takeover && native_diag.takeover_start == index);
  CHECK(native_diag.no_space && native_diag.entries == 31999 &&
        native_diag.linear == 31998 && !native_diag.other_stolen &&
        !native_diag.zero && !native_diag.invalid && native_diag.outside == 1 &&
        native_diag.repeated == 1 && native_diag.max_repeat == 1 &&
        native_diag.sample[0] == 0xb8301001U &&
        native_diag.sample[1] == 0xbc180001U && native_diag.sample[2] == 0xffffffedU);
  CHECK(R(0x6101c) == (1365U << 16 | 767U) && R(0x71188) == GM45_NATIVE_STRIDE);
  CHECK(R(0x7119c) == index*4096 && R(0x711ac) == R(0x7119c));
  CHECK(R(PWM_CONTROL2) == 0xe0000000U && R(PWM_CONTROL) == (7813U << 16 | 7813U));
  for(uint i = 0; i < NELEM(gtt); i++){
    uint expected = (bsm+i*4096U) | 1U;
    if(i == 32767)
      expected = 0xffffffedU;
    if(i >= index && i-index < GM45_NATIVE_PAGES)
      expected = V2P(pages[i-index]) | 1U;
    CHECK(gtt[i] == expected);
  }
  CHECK(!logcalls); gm45nativeinfo(); CHECK(logcalls == 7);
  pa = 0;
  reset();
  for(uint i = 1024; i < NELEM(gtt); i++) gtt[i] = 0x31fff001U;
  CHECK(gm45native(original_fb, &pa) && !pa && !allocations && !mapcalls); original();
  CHECK(native_diag.other_stolen == 31742 && native_diag.linear == 1 &&
        native_diag.repeated == 31743 && native_diag.max_repeat == 31743);
  for(uint i = 1024; i < NELEM(gtt); i++) CHECK(gtt[i] == 0x31fff001U);
  reset();
  for(uint i = 1024; i < NELEM(gtt); i++) gtt[i] = 0x31fff001U;
  gtt[1025] = 0; gtt[1026] = 2; gtt[1027] = 0x31001003U;
  gtt[1028] = (bsm+1028U*4096U) | 1U;
  CHECK(gm45native(original_fb, &pa) && !pa && !allocations && !mapcalls); original();
  CHECK(native_diag.zero == 1 && native_diag.invalid == 1 &&
        native_diag.outside == 1 && native_diag.linear == 2 &&
        native_diag.other_stolen == 31738);
  reset(); limit = 17;
  CHECK(gm45native(original_fb, &pa) && !pa && allocations == 17 && !mapcalls); original();
  reset(); mapfail = 1;
  CHECK(gm45native(original_fb, &pa) && !pa && allocations == GM45_NATIVE_PAGES && mapcalls == 1); original();
  reset(); failflip = 1;
  CHECK(gm45native(original_fb, &pa) && !pa && allocations == GM45_NATIVE_PAGES && mapcalls == 1); original();
  for(uint i = 1024; i < NELEM(gtt); i++) CHECK(!gtt[i]);
  reset(); core[(GTT_CONTROL-0x2000)/4] = 0;
  CHECK(!gm45native(original_fb, &pa) && pa && allocated == GM45_NATIVE_PAGES && !frees);
  CHECK(core[(GTT_CONTROL-0x2000)/4] == 0 && !logcalls);
  CHECK(native_diag.registers && native_diag.reservation);
  gm45nativeinfo();
  CHECK(logcalls == 3);
  reset(); ggc = mirror = 0x350;
  core[(GTT_CONTROL-0x2000)/4] = 0x30e00008U;
  CHECK(!gm45native(original_fb, &pa) && pa && allocated == GM45_NATIVE_PAGES && !frees);
  CHECK(core[(GTT_CONTROL-0x2000)/4] == 0x30e00008U);
  reset(); CHECK(!gm45native(original_fb, &pa) && pa && allocated == GM45_NATIVE_PAGES && !frees);
  index = (pa-active_aperture)/4096;
  CHECK(!(index & 31) && index > 1024 && index+GM45_NATIVE_PAGES <= NELEM(gtt));
  CHECK(R(0x6101c) == (1365U << 16 | 767U) && R(0x71188) == GM45_NATIVE_STRIDE);
  CHECK(R(0x7119c) == index*4096 && R(0x711ac) == R(0x7119c));
  CHECK(R(PFIT_CONTROL) == 0x20000000U && R(PANEL_STATUS) == 0xc0000000U);
  CHECK(R(PWM_CONTROL2) == 0xe0000000U && R(PWM_CONTROL) == (7813U << 16 | 7813U));
  CHECK(C(PLL_A+4) == 0x98000000U && R(LVDS) == 0xc0000300U);
  CHECK(R(0x61000) == (1600U << 16 | 1365U) && R(0x6100c) == (800U << 16 | 767U));
  for(uint i = 0; i < GM45_NATIVE_PAGES; i++){
    CHECK(gtt[index+i] == (V2P(pages[i]) | 1U));
    for(uint j = 0; j < sizeof(pages[i]); j++) CHECK(!pages[i][j]);
  }
  CHECK(native_scanout && gm45ggttget(&native_ggtt, native_scanout)->state == GGTT_PINNED);
  CHECK(gm45ggttget(&native_ggtt, native_scanout)->start == index);
  CHECK(gm45ggttrelease(&native_ggtt, native_scanout) < 0);
  CHECK(gm45native(original_fb, &pa) && allocated == GM45_NATIVE_PAGES);
  puts("gm45 native stolen GTT reservation allocation rejection rollback and fixed panel transition tests passed");
  return 0;
}
