/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include "types.h"
#include "defs.h"
#include "pci.h"
#include "gm45.h"
#include "memlayout.h"
#include "boothw.h"
#include "devices.h"
#include "spinlock.h"
#include "p9abi.h"
#include "mmu.h"

#define GM45_ID 0x2a428086U
#define REG_START 0x60000U
#define REG_END 0x72000U
#define REG_BAR_SIZE 0x400000U
#define PIPE_SOURCE 0x6001cU
#define PIPE_CONFIG 0x70008U
#define PIPE_FRAME 0x70040U
#define PLANE_CONTROL 0x70180U
#define PLANE_OFFSET 0x70184U
#define PLANE_STRIDE 0x70188U
#define PLANE_SURFACE 0x7019cU
#define PLANE_LIVE 0x701acU
#define PIPE_STEP 0x1000U
#define PLANE_ENABLE (1U << 31)
#define PLANE_FORMAT_MASK (15U << 26)
#define PLANE_XRGB (6U << 26)
#define PLANE_UNSUPPORTED ((1U << 20) | (1U << 15) | (1U << 10))
#define PIPE_ENABLED ((1U << 31) | (1U << 30))

#define LVDS 0x61180U
#define PANEL_STATUS 0x61200U
#define PWM_CONTROL2 0x61250U
#define PWM_CONTROL 0x61254U
#define PORT_ON (1U << 31)
#define PANEL_READY (1U << 30)
#define PWM_COMBINATION (1U << 30)
#define PWM_ACTIVE_LOW (1U << 28)
#define PWM_PHASE_IN (1U << 25)
#define PCI_LBPC 0xf4U
#define GMBUS_BASE 0x5100U
#define GMBUS_SELECT 0U
#define GMBUS_COMMAND 4U
#define GMBUS_STATUS 8U
#define GMBUS_DATA 12U
#define GMBUS_INDEX 32U
#define BUS_OWNED (1U << 15)
#define BUS_WAIT (1U << 14)
#define BUS_TIMEOUT (1U << 13)
#define BUS_READY (1U << 11)
#define BUS_NAK (1U << 10)
#define BUS_ACTIVE (1U << 9)
#define BUS_START (1U << 30)
#define BUS_CLEAR (1U << 31)
#define BUS_STOP (4U << 25)
#define BUS_INDEX_READ ((3U << 25) | (128U << 16) | (0x50U << 1) | 1U)

static volatile uint *active_regs;
static struct pci_device active_gpu;
static struct spinlock panel_lock;
static struct fbedid panel_edid;
static int edid_valid;
static uint active_plane, active_pipe, active_mmio, active_aperture, active_size;
static char *native_pages[GM45_NATIVE_PAGES];

static uint
regread(const volatile uint *regs, uint offset)
{
  return regs[(offset - REG_START) / sizeof(uint)];
}

static int
rangevalid(uint base, uint size)
{
  return base >= MMIO_MIN(physlimit) && size && size <= ~0U - base;
}

/* do not resize bars or enable a disabled graphics device */
static uint
bar(const struct pci_device *d, uint offset, uint flags)
{
  uint lo = pciread(d, offset);

  if((lo & 15) != flags || pciread(d, offset + 4))
    return 0;
  return lo & ~15U;
}

int
gm45edidvalid(const struct fbedid *edid)
{
  const uchar *b = edid->bytes;
  uint sum = 0;

  if(b[0] || b[7] || b[18] != 1 || b[19] > 4 || !(b[20] & 128))
    return 0;
  for(uint i = 1; i < 7; i++)
    if(b[i] != 255)
      return 0;
  for(uint i = 0; i < FB_EDID_SIZE; i++)
    sum += b[i];
  return !(sum & 255);
}

static int
buswait(const struct gm45io *bus, uint mask, uint want, int errors)
{
  for(uint i = 0; i < 1000; i++){
    uint s = bus->read(bus->cookie, GMBUS_STATUS);
    if(s == ~0U || (errors && (s & (BUS_TIMEOUT | BUS_NAK))))
      return -1;
    if((s & mask) == want)
      return 0;
    bus->delay(10);
  }
  return -1;
}

/* read only the base edid block from the internal panel ddc address */
int
gm45readedid(const struct gm45io *bus, struct fbedid *edid)
{
  struct fbedid tmp;
  void *c = bus->cookie;
  uint status = bus->read(c, GMBUS_STATUS);
  uint select;
  int result = -1;

  if(status == ~0U || (status & BUS_OWNED))
    return -1;
  /* reading status acquires the hardware semaphore */
  if(status & (BUS_ACTIVE | BUS_WAIT | BUS_TIMEOUT | BUS_NAK))
    goto release;
  select = bus->read(c, GMBUS_SELECT);
  if(select == ~0U || bus->read(c, GMBUS_INDEX) != 0)
    goto release;
  bus->write(c, GMBUS_SELECT, 3U);
  bus->write(c, GMBUS_COMMAND, BUS_START | BUS_INDEX_READ);
  for(uint i = 0; i < FB_EDID_SIZE; i += 4){
    uint word;
    if(buswait(bus, BUS_READY, BUS_READY, 1) < 0)
      goto stop;
    word = bus->read(c, GMBUS_DATA);
    for(uint j = 0; j < 4; j++)
      tmp.bytes[i+j] = word >> (j*8);
  }
  if(buswait(bus, BUS_WAIT, BUS_WAIT, 1) == 0 && gm45edidvalid(&tmp))
    result = 0;
stop:
  bus->write(c, GMBUS_COMMAND, BUS_START | BUS_STOP);
  if(buswait(bus, BUS_ACTIVE, 0, 0) < 0)
    result = -1;
  if(result < 0){
    bus->write(c, GMBUS_COMMAND, BUS_CLEAR);
    bus->write(c, GMBUS_COMMAND, 0);
  }
  bus->write(c, GMBUS_SELECT, select);
release:
  bus->write(c, GMBUS_STATUS, BUS_OWNED);
  if(result == 0)
    *edid = tmp;
  return result;
}

static uint
ddcread(void *cookie, uint offset)
{
  return ((volatile uint *)cookie)[offset/4];
}

static void
ddcwrite(void *cookie, uint offset, uint value)
{
  ((volatile uint *)cookie)[offset/4] = value;
}

static int
lvdsactive(void)
{
  uint port = regread(active_regs, LVDS);
  return port != ~0U && (port & PORT_ON) && ((port >> 30) & 1) == active_pipe;
}

static void
panelprobe(uint mmio)
{
  struct gm45io bus = {0, ddcread, ddcwrite, lapicdelay};

  if(!lvdsactive())
    return;
  cprintf("gm45: active LVDS panel on pipe %d\n", active_pipe);
  if((regread(active_regs, PANEL_STATUS) & 0xf0000000U) != (PORT_ON | PANEL_READY))
    return;
  bus.cookie = iomap(mmio + GMBUS_BASE, 0x24);
  if(bus.cookie && gm45readedid(&bus, &panel_edid) == 0){
    edid_valid = 1;
    cprintf("gm45: panel EDID base block verified\n");
  } else
    cprintf("gm45: panel EDID unavailable\n");
}

/* callers serialize pwm snapshots and updates */
static void
panelinfo(struct fbpanel *info)
{
  uint timing, control, pwm;
  const uchar *b = panel_edid.bytes;

  *info = (struct fbpanel){0};
  if(!lvdsactive())
    return;
  info->flags = FB_PANEL_LVDS;
  timing = regread(active_regs, 0x60000U + active_pipe * PIPE_STEP);
  if(timing != ~0U && (timing & 0xffff) < (timing >> 16) && (timing & 0xffff) < 8192)
    info->width = (timing & 0xffff) + 1;
  timing = regread(active_regs, 0x6000cU + active_pipe * PIPE_STEP);
  if(timing != ~0U && (timing & 0xffff) < (timing >> 16) && (timing & 0xffff) < 8192)
    info->height = (timing & 0xffff) + 1;
  if(edid_valid){
    info->flags |= FB_PANEL_EDID;
    if((b[24] & 2) && (b[54] || b[55])){
      info->preferred_width = b[56] | ((b[58] & 0xf0U) << 4);
      info->preferred_height = b[59] | ((b[61] & 0xf0U) << 4);
    }
  }
  if((regread(active_regs, PANEL_STATUS) & 0xf0000000U) != (PORT_ON | PANEL_READY))
    return;
  info->flags |= FB_PANEL_ON;
  control = regread(active_regs, PWM_CONTROL2);
  pwm = regread(active_regs, PWM_CONTROL);
  if(control == ~0U || pwm == ~0U || !(control & PORT_ON) ||
     ((control >> 29) & 1) != active_pipe || (control & PWM_PHASE_IN))
    return;
  info->period = pwm >> 16;
  info->duty = pwm & 0xffffU;
  if(control & PWM_COMBINATION)
    info->flags |= FB_PANEL_COMBINATION;
  if(control & PWM_ACTIVE_LOW)
    info->flags |= FB_PANEL_ACTIVE_LOW;
  if(info->period && info->duty <= info->period){
    info->flags |= FB_PANEL_PWM;
    /* restrict legacy adjustment to the firmware full duty active high mode */
    if((info->flags & (FB_PANEL_COMBINATION | FB_PANEL_ACTIVE_LOW)) == FB_PANEL_COMBINATION &&
       info->duty == info->period && pciread(&active_gpu, 0) == active_gpu.id){
      uint lbpc = pciread(&active_gpu, PCI_LBPC) & 255U;
      info->flags |= FB_PANEL_LBPC | (lbpc << FB_PANEL_LBPC_SHIFT);
    }
  }
}

int
gm45getpanel(struct fbpanel *info)
{
  if(!active_regs)
    return -P9_ENOTTY;
  acquire(&panel_lock);
  panelinfo(info);
  release(&panel_lock);
  return 0;
}

int
gm45getedid(struct fbedid *info)
{
  if(!active_regs || !edid_valid)
    return -P9_ENOTTY;
  *info = panel_edid;
  return 0;
}

int
gm45brightness(uint percent)
{
  struct fbpanel info;
  uint old, duty, value;
  int result = -P9_ENOTTY;

  if(percent < FB_BRIGHTNESS_MIN || percent > 100)
    return -P9_EINVAL;
  if(!active_regs)
    return result;
  acquire(&panel_lock);
  panelinfo(&info);
  if(!(info.flags & FB_PANEL_PWM))
    goto out;
  if(info.flags & FB_PANEL_COMBINATION){
    struct fbpanel again;
    uint lbpc = (info.flags & FB_PANEL_LBPC_MASK) >> FB_PANEL_LBPC_SHIFT;

    if(!(info.flags & FB_PANEL_LBPC))
      goto out;
    panelinfo(&again);
    if(again.flags != info.flags || again.period != info.period || again.duty != info.duty)
      goto out;
    /* leave the pwm register and adjacent pci scratch bytes untouched */
    result = pci_update8(&active_gpu, PCI_LBPC, lbpc, (255U * percent + 99) / 100) == 0 ? 0 : -P9_EIO;
    goto out;
  }
  old = regread(active_regs, PWM_CONTROL);
  if(old != (info.period << 16 | info.duty))
    goto out;
  duty = (info.period * percent + 99) / 100;
  value = (old & 0xffff0000U) | duty;
  active_regs[(PWM_CONTROL - REG_START)/4] = value;
  result = 0;
  if(regread(active_regs, PWM_CONTROL) != value){
    /* restore only when the firmware period remains unchanged */
    if((regread(active_regs, PWM_CONTROL) >> 16) == info.period)
      active_regs[(PWM_CONTROL - REG_START)/4] = old;
    result = -P9_EIO;
  }
out:
  release(&panel_lock);
  return result;
}

int
gm45scanout(const struct pci_device *d, uint fb, uint width, uint height,
            uint stride)
{
  volatile uint *regs;
  uint mmio, aperture, size, bytes, select, offset;

  active_regs = 0;
  edid_valid = 0;
  if(d->id != GM45_ID || d->class != 0x030000 || d->address != 0x80001000U)
    return 0;
  if(!(pciread(d, 4) & 2) || !bootfbsizevalid(width, height, stride, 1) || (stride & 63) ||
     (fb & 4095))
    return 0;
  mmio = bar(d, 0x10, 4);
  aperture = bar(d, 0x18, 12);
  select = (pciread(d, 0x60) >> 17) & 3;
  if(select == 2)
    return 0;
  size = (128U << 20) << (select == 3 ? 2 : select);
  bytes = stride * height;
  if(!rangevalid(mmio, REG_BAR_SIZE) || (mmio & (REG_BAR_SIZE - 1)) ||
     !rangevalid(aperture, size) || (aperture & (size - 1)) ||
     (mmio < aperture + size && aperture < mmio + REG_BAR_SIZE) ||
     fb < aperture || bytes > size || fb - aperture > size - bytes)
    return 0;
  regs = iomap(mmio + REG_START, REG_END - REG_START);
  if(!regs)
    return 0;
  offset = fb - aperture;
  for(uint plane = 0; plane < 2; plane++){
    uint p = plane * PIPE_STEP;
    uint control = regread(regs, PLANE_CONTROL + p);
    uint pipe = (control >> 24) & 3;
    uint source, config;

    if(!(control & PLANE_ENABLE) || (control & PLANE_FORMAT_MASK) != PLANE_XRGB ||
       (control & PLANE_UNSUPPORTED) || pipe > 1)
      continue;
    config = regread(regs, PIPE_CONFIG + pipe * PIPE_STEP);
    source = regread(regs, PIPE_SOURCE + pipe * PIPE_STEP);
    if(config == ~0U || (config & PIPE_ENABLED) != PIPE_ENABLED ||
       source != ((width - 1) << 16 | (height - 1)) ||
       regread(regs, PLANE_STRIDE + p) != stride ||
       regread(regs, PLANE_OFFSET + p) != 0 ||
       regread(regs, PLANE_SURFACE + p) != offset ||
       regread(regs, PLANE_LIVE + p) != offset)
      continue;
    initlock(&panel_lock, "gm45 panel");
    active_gpu = *d;
    active_regs = regs;
    active_plane = plane;
    active_pipe = pipe;
    active_mmio = mmio;
    active_aperture = aperture;
    active_size = size;
    cprintf("gm45: firmware scanout verified plane %d pipe %d %dx%d stride %d\n",
            plane, pipe, width, height, stride);
    panelprobe(mmio);
    if(width == BOOT_FB_NATIVE_WIDTH && height == BOOT_FB_MAX_HEIGHT){
      struct fbpanel info;
      panelinfo(&info);
      if((info.flags & (FB_PANEL_LVDS | FB_PANEL_ON | FB_PANEL_EDID)) ==
         (FB_PANEL_LVDS | FB_PANEL_ON | FB_PANEL_EDID) &&
         info.width == width && info.height == height &&
         info.preferred_width == width && info.preferred_height == height)
        cprintf("gm45: framebuffer matches native LVDS panel %dx%d\n", width, height);
    }
    return 1;
  }
  cprintf("gm45: firmware scanout does not match VBE framebuffer\n");
  return 0;
}

int
gm45getscanout(struct fbscanout *info)
{
  if(!active_regs)
    return -1;
  *info = (struct fbscanout){active_plane, active_pipe,
    regread(active_regs, PIPE_FRAME + active_pipe * PIPE_STEP)};
  return 0;
}

#define GTT_OFFSET 0x200000U
#define GTT_CONTROL 0x2020U
#define GM45_HOST_ID 0x2a408086U
#define PCI_GGC 0x52U
#define PCI_BSM 0x5cU
#define PCI_TOLUD 0xb0U
#define RING_TAIL 0x2030U
#define RING_HEAD 0x2034U
#define RING_CONTROL 0x203cU
#define BSD_RING_BASE 0x4000U
#define FENCE_BASE 0x3000U
#define DPFC_CONTROL 0x3208U
#define PFIT_CONTROL 0x61230U
#define PANEL_CONTROL 0x61204U
#define PLL_A 0x6014U

struct modeio {
  volatile uint *display, *clock;
};

static uint
moderead(void *cookie, uint offset)
{
  struct modeio *io = cookie;
  if(offset == PLL_A || offset == PLL_A + 4)
    return io->clock[(offset - 0x6000U)/4];
  return regread(io->display, offset);
}

static void
modewrite(void *cookie, uint offset, uint value)
{
  struct modeio *io = cookie;
  if(offset == PLL_A || offset == PLL_A + 4)
    io->clock[(offset - 0x6000U)/4] = value;
  else
    io->display[(offset - REG_START)/4] = value;
}

static struct {
  uint control, ggc, mirror, bsm, tolud, limit;
  uint gttbase, size, top;
  uint entry_index, entry, entries, zero, invalid;
  uint surface, first_tail, last_tail, sample[3];
  uint linear, repeated, other_stolen, outside, max_repeat;
  uint takeover_start;
  int registers, reservation, bad_entry, no_space, takeover;
} native_diag;

/* print after the console releases its lock */
void
gm45nativeinfo(void)
{
  if(native_diag.registers)
    cprintf("gm45: GTT control 0x%x GGC 0x%x mirror 0x%x BSM 0x%x TOLUD 0x%x physlimit 0x%x\n",
            native_diag.control, native_diag.ggc, native_diag.mirror,
            native_diag.bsm, native_diag.tolud, native_diag.limit);
  if(native_diag.reservation)
    cprintf("gm45: GTT reserved 0x%x-0x%x table %d KiB stolen 0x%x-0x%x\n",
            native_diag.gttbase, native_diag.bsm, native_diag.size/1024,
            native_diag.bsm, native_diag.top);
  if(native_diag.bad_entry)
    cprintf("gm45: firmware GTT entry %d = 0x%x outside stolen scanout\n",
            native_diag.entry_index, native_diag.entry);
  if(native_diag.no_space){
    cprintf("gm45: GTT %d entries after surface: %d zero %d nonzero invalid; need %d aligned zero entries\n",
            native_diag.entries, native_diag.zero, native_diag.invalid, GM45_NATIVE_PAGES);
    cprintf("gm45: GTT surface %d tail %d-%d PTE first 0x%x middle 0x%x last 0x%x\n",
            native_diag.surface, native_diag.first_tail, native_diag.last_tail,
            native_diag.sample[0], native_diag.sample[1], native_diag.sample[2]);
    cprintf("gm45: GTT tail linear %d other stolen %d outside or flags %d; first PTE repeats %d longest run %d\n",
            native_diag.linear, native_diag.other_stolen, native_diag.outside,
            native_diag.repeated, native_diag.max_repeat);
  }
  if(native_diag.takeover)
    cprintf("gm45: verified linear stolen range; remap attempt %d PTEs at %d\n",
            GM45_NATIVE_PAGES, native_diag.takeover_start);
}

/* classify mappings without claiming or modifying firmware entries */
static void
nativegttlayout(const volatile uint *gtt, uint entries, uint first,
                uint stolen, uint top)
{
  uint tail = first+769U, previous = 0, run = 0;

  native_diag.surface = first;
  native_diag.entries = entries-tail;
  native_diag.first_tail = tail;
  native_diag.last_tail = entries ? entries-1 : 0;
  if(tail < entries){
    native_diag.sample[0] = gtt[tail];
    native_diag.sample[1] = gtt[tail+(entries-tail)/2];
    native_diag.sample[2] = gtt[entries-1];
  }
  for(uint i = tail; i < entries; i++){
    uint entry = gtt[i], backing = entry & ~4095U;
    if(!entry)
      native_diag.zero++;
    else if(!(entry & 1U))
      native_diag.invalid++;
    else if((entry & 4095U) != 1U || backing < stolen || backing >= top)
      native_diag.outside++;
    else if(backing-stolen == i*4096U)
      native_diag.linear++;
    else
      native_diag.other_stolen++;
    if(entry == native_diag.sample[0])
      native_diag.repeated++;
    run = i != tail && entry == previous ? run+1 : 1;
    if(run > native_diag.max_repeat)
      native_diag.max_repeat = run;
    previous = entry;
  }
  native_diag.no_space = 1;
}

/* g4x reserves the gtt through the host bridge rather than the legacy enable bit */
static const char *
nativegtt(uint control, uint *stolen, uint *top)
{
  static const uint sizes[] = {512, 256, 128, 1024, 2048, 1536, 0, 0};
  static const uint data_mib[] = {0, 0, 0, 0, 0, 32, 0, 64,
                                  128, 256, 96, 160, 224, 352, 0, 0};
  const struct pci_device host = {0x80000000U, GM45_HOST_ID, 0x060000};
  uint ggc, mirror, bsm, tolud, reserve, data, size, base, gttbase;

  if(active_gpu.address != 0x80001000U || pciread(&host, 0) != host.id ||
     pciread(&active_gpu, 0) != active_gpu.id)
    return "GM45 host bridge or graphics function unavailable";
  ggc = pciread(&host, PCI_GGC) >> 16;
  mirror = pciread(&active_gpu, PCI_GGC) >> 16;
  bsm = pciread(&active_gpu, PCI_BSM);
  tolud = pciread(&host, PCI_TOLUD) & 0xffffU;
  native_diag.control = control;
  native_diag.ggc = ggc;
  native_diag.mirror = mirror;
  native_diag.bsm = bsm;
  native_diag.tolud = tolud;
  native_diag.limit = physlimit;
  native_diag.registers = 1;
  if(ggc != mirror || (ggc & 0xf002U) || (bsm & 0xfffffU) ||
     (tolud & 15U))
    return "invalid graphics stolen memory registers";
  data = data_mib[(ggc >> 4) & 15] << 20;
  switch((ggc >> 8) & 15){
  case 1: reserve = 1U << 20; break;
  case 3: reserve = 2U << 20; break;
  default: return "unsupported GTT reservation (disabled or VT mode)";
  }
  tolud <<= 16;
  if(!data || data >= tolud || bsm != tolud-data || bsm < reserve)
    return "inconsistent graphics stolen memory range";
  gttbase = bsm-reserve;
  if(gttbase < physlimit)
    return "GTT reservation overlaps physical allocator";
  size = sizes[(control >> 1) & 7] * 1024U;
  base = control & ~4095U;
  if((control & 0xff0U) || !size || size > reserve ||
     size < active_size/1024 || (base && base != gttbase))
    return "unsupported GTT control or table size";
  *stolen = bsm;
  *top = tolud;
  native_diag.gttbase = gttbase;
  native_diag.size = size;
  native_diag.top = tolud;
  native_diag.reservation = 1;
  return 0;
}

/* no dma or auxiliary planes may refer to the new aperture range */
static const char *
nativesnapshot(struct gm45mode *m, const struct gm45io *io, uint oldfb,
               const volatile uint *core, const volatile uint *sprites)
{
  struct fbpanel panel;
  uint p = active_pipe * PIPE_STEP, d = active_plane * PIPE_STEP;
  static const uint ports[] = {0x61100, 0x61140, 0x61160, 0x64100, 0x64200, 0x64300};

  panelinfo(&panel);
  if((panel.flags & (FB_PANEL_LVDS | FB_PANEL_ON | FB_PANEL_EDID | FB_PANEL_PWM)) !=
     (FB_PANEL_LVDS | FB_PANEL_ON | FB_PANEL_EDID | FB_PANEL_PWM) ||
     panel.width != 1366 || panel.height != 768 ||
     panel.preferred_width != 1366 || panel.preferred_height != 768)
    return "panel or EDID geometry not supported";
  if((core[(RING_CONTROL-0x2000)/4] & 1) ||
     (core[(DPFC_CONTROL-0x2000)/4] & PORT_ON))
    return "render ring or framebuffer compression active";
  if((regread(active_regs, PIPE_CONFIG + (1-active_pipe)*PIPE_STEP) & PIPE_ENABLED) ||
     (regread(active_regs, PLANE_CONTROL + (1-active_plane)*PIPE_STEP) & PLANE_ENABLE) ||
     (regread(active_regs, 0x70080) & 0x27U) ||
     (regread(active_regs, 0x700c0) & 0x27U) ||
     !(regread(active_regs, 0x71400) & PORT_ON) ||
     (sprites[0x180/4] & PORT_ON) || (sprites[0x1180/4] & PORT_ON))
    return "another display plane or pipe active";
  for(uint i = 0; i < NELEM(ports); i++)
    if(regread(active_regs, ports[i]) & PORT_ON)
      return "external display port active";

  *m = (struct gm45mode){
    active_pipe, active_plane,
    regread(active_regs, PIPE_SOURCE+p), regread(active_regs, PLANE_STRIDE+d),
    regread(active_regs, PLANE_SURFACE+d), regread(active_regs, PFIT_CONTROL),
    regread(active_regs, PLANE_CONTROL+d), regread(active_regs, PIPE_CONFIG+p),
    regread(active_regs, LVDS), io->read(io->cookie, PLL_A+active_pipe*4),
    regread(active_regs, PANEL_CONTROL), regread(active_regs, PWM_CONTROL2),
    regread(active_regs, PWM_CONTROL)
  };
  if(m->source != (1023U << 16 | 767U) || m->stride != 4096 ||
     m->surface != oldfb-active_aperture || (m->surface & 0x1ffffU) ||
     (m->control & (PLANE_ENABLE | PLANE_FORMAT_MASK)) != (PLANE_ENABLE | PLANE_XRGB) ||
     ((m->control >> 24) & 3) != active_pipe ||
     (m->control & (PLANE_UNSUPPORTED | (7U << 21) | (1U << 9))) ||
     !(m->fitter & PORT_ON) || ((m->fitter >> 29) & 3) != active_pipe ||
     (m->config & PIPE_ENABLED) != PIPE_ENABLED ||
     (m->config & ((7U << 21) | (3U << 18))) ||
     !(m->pll & PORT_ON) || m->pll == ~0U || !(m->power & 1) ||
     (m->power & 0xfff8U) || ((m->power >> 16) != 0 && (m->power >> 16) != 0xabcdU) ||
     gm45modecheck(io, m) < 0)
    return "firmware mode not eligible for native switch";
  return 0;
}

static void
nativefree(uint count)
{
  while(count){
    count--;
    kfree(native_pages[count]);
    native_pages[count] = 0;
  }
}

/* a verified linear aperture has reconstructible original ptes */
static uint
nativepte(uint backing, uint index)
{
  return backing ? (backing+index*PGSIZE) | 1U : 0;
}

/* gen4 fences affect cpu aperture accesses even for a linear plane */
static int
nativeunfenced(const volatile uint *core, uint start, uint count)
{
  uint end = start+count;

  for(uint i = 0; i < 16; i++){
    uint lo = core[(FENCE_BASE-0x2000)/4+2*i];
    uint hi = core[(FENCE_BASE-0x2000)/4+2*i+1];
    if((lo & 1U) && (lo/PGSIZE > hi/PGSIZE ||
       (lo/PGSIZE < end && hi/PGSIZE >= start)))
      return 0;
  }
  return 1;
}

/* reserve the firmware surface and final page and verify only a candidate range */
static int
nativelinear(const volatile uint *gtt, uint entries, uint first,
             uint stolen, uint top, const volatile uint *core)
{
  uint run = 0;

  if(first || entries != (128U << 20)/PGSIZE ||
     top-stolen != entries*PGSIZE)
    return -1;
  for(uint i = entries-1; i > first+769U; ){
    i--;
    run = gtt[i] == nativepte(stolen, i) ? run+1 : 0;
    if(run >= GM45_NATIVE_PAGES && !(i & 31U) &&
       nativeunfenced(core, i, GM45_NATIVE_PAGES))
      return i;
  }
  return -1;
}

static int
nativeringempty(const volatile uint *ring)
{
  return !(ring[(RING_CONTROL-0x2000)/4] & 1U) &&
    (ring[(RING_HEAD-0x2000)/4] & 0x001ffffcU) ==
    (ring[(RING_TAIL-0x2000)/4] & 0x001ffff8U);
}

static void
nativerestore(volatile uint *gtt, uint start, uint count, uint backing)
{
  for(uint i = 0; i < count; i++)
    gtt[start+i] = nativepte(backing, start+i);
  for(uint i = 0; i < count; i++)
    if(gtt[start+i] != nativepte(backing, start+i))
      panic("gm45: GTT rollback failed; reboot without fb=gm45");
}

/* called once during boot with the console locked and before user mappings */
const char *
gm45native(uint oldfb, uint *newfb)
{
  struct modeio mapping = {active_regs, 0};
  struct gm45io io = {&mapping, moderead, modewrite, lapicdelay};
  struct gm45mode saved, native;
  volatile uint *core, *sprites, *gtt, *bsd = 0;
  uint stolen, top, first, entries, pa, count = 0, backing = 0;
  int start;
  const char *reason;
  extern pde_t *kpgdir;

  memset(&native_diag, 0, sizeof(native_diag));
  if(!active_regs || active_gpu.id != GM45_ID || !edid_valid ||
     oldfb < active_aperture || native_pages[0])
    return "no verified firmware scanout or EDID";
  if(freemem() < (int)(GM45_NATIVE_PAGES*PGSIZE + 8U*1024*1024))
    return "insufficient free memory";
  core = iomap(active_mmio+0x2000, 0x2000);
  mapping.clock = iomap(active_mmio+0x6000, 0x1000);
  sprites = iomap(active_mmio+0x72000, 0x2000);
  if(!core || !mapping.clock || !sprites)
    return "cannot map graphics registers";
  reason = nativesnapshot(&saved, &io, oldfb, core, sprites);
  if(reason)
    return reason;
  reason = nativegtt(core[(GTT_CONTROL-0x2000)/4], &stolen, &top);
  if(reason)
    return reason;
  entries = active_size / PGSIZE;
  gtt = iomap(active_mmio+GTT_OFFSET, entries*sizeof(uint));
  if(!gtt)
    return "cannot map GTT";
  first = saved.surface / PGSIZE;
  if(first >= entries || 768U >= entries-first)
    return "firmware scanout outside GTT";
  for(uint i = first; i < first+768U; i++){
    uint entry = gtt[i];
    uint backing = entry & ~4095U;
    if((entry & 4095U) != 1 || backing < stolen || backing >= top){
      native_diag.entry_index = i;
      native_diag.entry = entry;
      native_diag.bad_entry = 1;
      return "firmware surface is not reserved graphics memory";
    }
  }
  start = gm45gttspace(gtt, entries, first+769U, GM45_NATIVE_PAGES);
  if(start < 0){
    nativegttlayout(gtt, entries, first, stolen, top);
    /* the opt in boot path may take over a verified linear range */
    start = nativelinear(gtt, entries, first, stolen, top, core);
    if(start < 0)
      return "no unused aligned GTT range or verified unfenced linear range";
    if(!nativeringempty(core))
      return "firmware render ring not empty";
    bsd = iomap(active_mmio+BSD_RING_BASE, 0x1000);
    if(!bsd || !nativeringempty(bsd))
      return "firmware video ring unavailable or not empty";
    /* gm45 uses sprites and has no legacy overlay support in i915 */
    backing = stolen;
  }
  if(!nativeunfenced(core, start, GM45_NATIVE_PAGES))
    return "native GTT range overlaps firmware fence";
  pa = active_aperture + (uint)start*PGSIZE;
  for(; count < GM45_NATIVE_PAGES; count++){
    native_pages[count] = kalloc();
    if(!native_pages[count]){
      nativefree(count);
      return "scanout allocation failed";
    }
    memset(native_pages[count], 0, PGSIZE);
  }
  if(mappages(kpgdir, (void*)FB_NATIVE_VIRT, GM45_NATIVE_BYTES, pa,
              PTE_W | PTE_PCD | PTE_PWT) < 0){
    nativefree(count);
    return "cannot map native framebuffer";
  }
  if(!nativeunfenced(core, start, GM45_NATIVE_PAGES) ||
     (backing && (!nativeringempty(core) || !nativeringempty(bsd) ||
                  gm45modecheck(&io, &saved) < 0))){
    nativefree(count);
    return "firmware engine, fence or mode changed before installation";
  }
  for(uint i = 0; i < count; i++)
    if(gtt[start+i] != nativepte(backing, (uint)start+i)){
      nativefree(count);
      return "GTT range changed before installation";
    }
  if(backing){
    native_diag.takeover = 1;
    native_diag.takeover_start = start;
  }
  /* no direct map access to these pages after the uncached aperture is published */
#ifndef P9_GM45_HOST_TEST
  asm volatile("wbinvd" ::: "memory");
#endif
  for(uint i = 0; i < count; i++){
    uint entry = V2P(native_pages[i]) | 1U;
    gtt[start+i] = entry;
    if(gtt[start+i] != entry){
      nativerestore(gtt, start, i+1, backing);
      nativefree(count);
      return "GTT write failed";
    }
  }
  native = saved;
  native.source = 1365U << 16 | 767U;
  native.stride = GM45_NATIVE_STRIDE;
  native.surface = (uint)start*PGSIZE;
  native.fitter &= ~PORT_ON;
  if(gm45modeapply(&io, &native, saved.surface) < 0){
    if(gm45modecheck(&io, &saved) < 0 && gm45modeapply(&io, &saved, native.surface) < 0)
      panic("gm45: mode rollback failed; reboot without fb=gm45");
    nativerestore(gtt, start, count, backing);
    nativefree(count);
    return "mode switch rejected; firmware scanout restored";
  }
  *newfb = pa;
  return 0;
}
