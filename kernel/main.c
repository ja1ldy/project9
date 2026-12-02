/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include "types.h"
#include "disk.h"
#include "boothw.h"
#include "klog.h"
#include "version.h"
#include "cpufeatures.h"
#include "install.h"
#include "defs.h"
#include "param.h"
#include "pci.h"
#include "memlayout.h"
#include "mmu.h"
#include "proc.h"
#include "x86.h"
#define P9_RANDOM_KERNEL
#include "random.h"

// conservative fallback for an invalid boot handoff
uint physlimit = BOOT_MAP_LIMIT;
_Static_assert(BOOT_MAP_LIMIT <= INSTALL_RAM_BASE, "bootstrap overlaps ram root");
static void startothers(void);
static void mpmain(void)  __attribute__((noreturn));
extern pde_t *kpgdir;
extern const char *mp_source;
extern char end[]; // first address after kernel loaded from elf file

static void
bootmark(const struct boothw *hw, const char *s)
{
  volatile ushort *vga = P2V(0xb8f04);

  if(hw->magic != BOOTHW_MAGIC || hw->text_boot != BOOTHW_TEXT_MAGIC)
    return;
  for(int i = 0; i < 78; i++)
    vga[i] = 0x0f00 | (*s ? (uchar)*s++ : ' ');
}

// bootstrap processor starts running c code here
// allocate a real stack and switch to it first
// doing some setup required for memory allocator to work
int
main(void)
{
  const struct boothw *hw = P2V(BOOTHW_ADDR);
  int options = hw->magic == BOOTHW_MAGIC && bootoptsvalid(&hw->options);
  int detected;

  if(hw->magic == BOOTHW_MAGIC && hw->memend >= 8 * 1024 * 1024)
    physlimit = (hw->memend < PHYSTOP ? hw->memend : PHYSTOP) & ~(PGSIZE-1);
  bootmark(hw, " allocator");
  kinit1(end, P2V(BOOT_MAP_LIMIT)); // phys page allocator
  bootmark(hw, " framebuffer");
  fbinit();
  bootmark(hw, " page tables");
  kvmalloc();      // kernel page table
  bootmark(hw, " cpu discovery");
  mpinit();        // detect other processors
  detected = ncpu;
  if(options && (hw->options.flags & BOOT_NOSMP))
    ncpu = 1;
  bootmark(hw, " local apic");
  lapicinit();     // interrupt controller
  bootmark(hw, " segments and pic");
  seginit();       // segment descriptors
  picinit();       // disable pic
  bootmark(hw, " ioapic");
  ioapicinit();    // another interrupt controller
  bootmark(hw, " console");
  consoleinit();   // console hardware
  bootmark(hw, " serial");
  if(options)
    kloglevel(hw->options.loglevel);
  uartinit();      // serial port
  bootmark(hw, " console ready");
  cprintf("Project9 i386 kernel\n");
  klogprintf(KLOG_NOTICE, "kernel: %s, i486 instruction baseline\n", PROJECT9_RELEASE);
  if(hw->magic == BOOTHW_MAGIC && !options)
    klogprintf(KLOG_WARNING, "boot: missing or invalid options, using defaults\n");
  if(options){
    klogprintf(KLOG_NOTICE, "boot: loglevel=%d smp=%s\n", hw->options.loglevel,
               hw->options.flags & BOOT_NOSMP ? "off" : "on");
    klogprintf(KLOG_DEBUG, "boot: option flags 0x%x, firmware CPUs %d\n", hw->options.flags, detected);
    if(hw->options.flags & BOOT_DEBUG){
      uint regs[4];
      if(x86_has_cpuid()){
        x86_cpuid(0, 0, regs);
        if(regs[0] >= 1){
          x86_cpuid(1, 0, regs);
          klogprintf(KLOG_DEBUG, "cpu: CPUID signature 0x%x ecx 0x%x edx 0x%x\n", regs[0], regs[2], regs[3]);
        }
      }
    }
  }
  if(options && (hw->options.flags & BOOT_DATA_NOEXEC)){
    diskdatanoexec();
    klogprintf(KLOG_NOTICE, "boot: secondary data volume noexec requested\n");
  }
  if(options && (hw->options.flags & BOOT_ROOT_RO)){
#ifdef P9_LEGACY_ROOT
    panic("read-only root unsupported by legacy filesystem kernel");
#else
    diskrootreadonly();
    klogprintf(KLOG_NOTICE, "boot: read-only root requested\n");
#endif
  }
  cprintf("mem: kernel end pa 0x%x, physical allocation limit 0x%x (%d MiB)\n", V2P(end), physlimit, physlimit / (1024*1024));
  cprintf("mem: kernel page directory pa 0x%x, page size %d bytes\n", V2P(kpgdir), PGSIZE);
  if(hw->magic == BOOTHW_MAGIC){
    cprintf("boot: BIOS drive 0x%x, root LBA %d, sectors %d\n", hw->bios_drive, hw->root_lba, hw->root_sectors);
    if(hw->ram_root_bytes)
      cprintf("boot: RAM root pa 0x%x, %d bytes reserved\n", INSTALL_RAM_BASE, hw->ram_root_bytes);
    else if(hw->root_sectors)
      cprintf("boot: direct media root no RAM image reserved\n");
  }
  if(hw->magic == BOOTHW_MAGIC)
    cprintf("mem: BIOS contiguous RAM end 0x%x, direct-map ceiling %d MiB\n",
            hw->memend, PHYSTOP / (1024*1024));
  cprintf("mem: process kernel stacks have unmapped guard pages\n");
  fblog();
  ioapiclog();
  cprintf("cpu: %s reports %d processor%s\n", mp_source, detected, detected == 1 ? "" : "s");
  if(detected != ncpu)
    klogprintf(KLOG_NOTICE, "cpu: secondary processors disabled by boot option\n");
  acpiinit();
  cprintf("cpu: %s floating point context\n", fpumode());
  pinit();         // process table
  ps2init();
  memorydevinit();
  rtcinit();
  fbdevinit();
  tvinit();        // trap vectors
  fileinit();
  accountinit();      // file table
  randominit();
  startothers();   // start other processors
  if(hw->magic == BOOTHW_MAGIC && hw->ram_root_bytes){
    // never expose a ram disk as storage if its pages were given to kalloc
    if(hw->ram_root_bytes > INSTALL_RAM_MAX || hw->ram_root_bytes % 512 ||
       hw->ram_root_bytes / 512 != hw->root_sectors ||
       physlimit <= INSTALL_RAM_BASE ||
       hw->ram_root_bytes >= physlimit - INSTALL_RAM_BASE)
      panic("invalid RAM root memory bounds");
    kinit2(P2V(BOOT_MAP_LIMIT), P2V(INSTALL_RAM_BASE));
    freerange(P2V(INSTALL_RAM_BASE + hw->ram_root_bytes), P2V(physlimit));
  } else
    kinit2(P2V(BOOT_MAP_LIMIT), P2V(physlimit));
  cprintf("mem: physical page allocator ready, %d KiB free\n", freemem() / 1024);
  pciinit();
  kvmseal();
  cprintf("init: creating first user process\n");
  userinit();      // first user process
  mpmain();        // finish this processors setup
}

// Other CPUs jump here from entryother.S.
static void
mpenter(void)
{
  switchkvm();
  seginit();
  lapicinit();
  mpmain();
}

// common cpu setup code
static void
mpmain(void)
{
  idtinit();
  cprintf("cpu%d: APIC id %d, interrupt descriptor table loaded\n", cpuid(), lapicid());       // load idt register
  cprintf("cpu%d: SMEP %s\n", cpuid(), x86smepinit() ? "enabled" : "unavailable");
  xchg(&(mycpu()->started), 1); // tell startothers() we're up
  scheduler();     // start running processes
}

extern pde_t entrypgdir[];  // For entry.S

// Start the non-boot (AP) processors.
static void
startothers(void)
{
  extern uchar _binary_entryother_start[], _binary_entryother_size[];
  uchar *code;
  struct cpu *c;
  char *stack;

  // Write entry code to unused memory at 0x7000.
  // The linker has placed the image of entryother.S in
  // _binary_entryother_start.
  code = P2V(0x7000);
  memmove(code, _binary_entryother_start, (uptr)_binary_entryother_size);

  for(c = cpus; c < cpus+ncpu; c++){
    if(c == mycpu())  // We've started already.
      continue;

    // Tell entryother.S what stack to use, where to enter, and what
    // pgdir to use we cannot use kpgdir yet because the ap processor
    // is running in low memory so we use entrypgdir for the aps too
    stack = kalloc();
    if(!stack){
      klogprintf(KLOG_ERR, "cpu: no stack for apic %d\n", c->apicid);
      break;
    }
    *(void**)(code-4) = stack + KSTACKSIZE;
    *(void(**)(void))(code-8) = mpenter;
    *(int**)(code-12) = (void *) V2P(entrypgdir);

    lapicstartap(c->apicid, V2P(code));

    // wait for cpu to finish mpmain()
    for(uint tries = 0; tries < 500 && !__atomic_load_n(&c->started, __ATOMIC_ACQUIRE); tries++)
      lapicdelay(1000);
    if(!__atomic_load_n(&c->started, __ATOMIC_ACQUIRE)){
      // leave the trampoline and its stack reserved for a late processor
      klogprintf(KLOG_WARNING, "cpu: startup timed out at apic %d\n", c->apicid);
      break;
    }
  }
}

// the boot page table used in entry s and entryother s
// page directories and page tables must start on page boundaries
// hence the aligned attribute
// pte ps in a page directory entry enables 4mbyte pages

__attribute__((__aligned__(PGSIZE)))
pde_t entrypgdir[NPDENTRIES] = {
  // map the first eight mib at low and high addresses
  [0] = (0) | PTE_P | PTE_W | PTE_PS,
  [1] = 0x400000 | PTE_P | PTE_W | PTE_PS,
  [KERNBASE>>PDXSHIFT] = (0) | PTE_P | PTE_W | PTE_PS,
  [(KERNBASE>>PDXSHIFT)+1] = 0x400000 | PTE_P | PTE_W | PTE_PS,
};


//PAGEBREAK!
// blank page
//PAGEBREAK!
// blank page
//PAGEBREAK!
// blank page

