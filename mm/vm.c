/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include "param.h"
#include "types.h"
#include "kassert.h"
#include "defs.h"
#include "x86.h"
#include "memlayout.h"
#include "mmu.h"
#include "proc.h"
#include "p9abi.h"
#include "elf.h"
#include "spinlock.h"
#include "sleeplock.h"
#include "fs.h"
#include "file.h"
#include "exec_layout.h"
#define P9_RANDOM_KERNEL
#include "random.h"

_Static_assert(PHYSTOP <= IO_VIRT - KERNBASE, "direct map overlaps mmio");
_Static_assert(PHYSTOP <= 0x7fffffff, "memory byte count exceeds int");
extern char data[];  // defined by kernel.ld
pde_t *kpgdir;  // for use in scheduler()
static int kmapsealed;

// Set up CPU's kernel segment descriptors.
// run once on entry on each cpu
void
seginit(void)
{
  struct cpu *c;

  // Map "logical" addresses to virtual addresses using identity map.
  // cannot share a code descriptor for both kernel and user
  // because it would have to have DPL_USR, but the CPU forbids
  // an interrupt from CPL=0 to DPL=3.
  c = &cpus[cpuid()];
  c->gdt[SEG_KCODE] = SEG(STA_X|STA_R, 0, 0xffffffff, 0);
  c->gdt[SEG_KDATA] = SEG(STA_W, 0, 0xffffffff, 0);
  c->gdt[SEG_UCODE] = SEG(STA_X|STA_R, 0, 0xffffffff, DPL_USER);
  c->gdt[SEG_UDATA] = SEG(STA_W, 0, 0xffffffff, DPL_USER);
  c->kguard = EXEC_GUARD_FALLBACK;
  c->gdt[SEG_KGUARD] = SEG16(0, &c->kguard, sizeof(c->kguard)-1, 0);
  lgdt(c->gdt, sizeof(c->gdt));
  loadgs(SEG_KGUARD << 3);
  fpuinit();
}

// return the address of the pte in page table pgdir
// that corresponds to virtual address va.  If alloc!=0,
// create any required page table pages
static pte_t *
walkpgdir(pde_t *pgdir, const void *va, int alloc)
{
  pde_t *pde;
  pte_t *pgtab;

  pde = &pgdir[PDX(va)];
  if(*pde & PTE_P){
    pgtab = (pte_t*)P2V(PTE_ADDR(*pde));
  } else {
    if(!alloc || (pgtab = (pte_t*)kalloc()) == 0)
      return 0;
    /* start with no present mappings */
    memset(pgtab, 0, PGSIZE);
    /* user page permissions are further restricted by individual ptes */
    *pde = V2P(pgtab) | PTE_P | PTE_W |
           ((uptr)va < KERNBASE ? PTE_U : 0);
  }
  return &pgtab[PTX(va)];
}

// create ptes for virtual addresses starting at va that refer to
// physical addresses starting at pa va and size might not
// be page aligned
int
mappages(pde_t *pgdir, void *va, uint size, uint pa, int perm)
{
  char *a, *last;
  pte_t *pte;

  if(!size || size-1 > ~(uptr)0-(uptr)va || (pa & (PGSIZE-1)) ||
     !kmapallowed((uptr)va, size, perm, kmapsealed))
    return -1;
  if((uptr)va < KSTACK_END && (uptr)va + size - 1 >= KSTACK_VIRT)
    return -1;
  a = (char*)PGROUNDDOWN((uptr)va);
  last = (char*)PGROUNDDOWN(((uptr)va) + size - 1);
  for(;;){
    if((pte = walkpgdir(pgdir, a, 1)) == 0)
      return -1;
    if(*pte & PTE_P)
      panic("remap");
    *pte = pa | perm | PTE_P;
    if(a == last)
      break;
    a += PGSIZE;
    pa += PGSIZE;
  }
  return 0;
}

// There is one page table per process, plus one that's used when
// a CPU is not running any process (kpgdir). The kernel uses the
// current process's page table during system calls and interrupts;
// page protection bits prevent user code from using the kernel's
// mappings
//
// setupkvm() and exec() set up every page table like this:
//
//   0..KERNBASE: user memory (text+data+stack+heap), mapped to
// phys memory allocated by the kernel
//   KERNBASE..KERNBASE+EXTMEM: mapped to 0..EXTMEM (for I/O space)
//   KERNBASE+EXTMEM..data: mapped to EXTMEM..V2P(data)
//                for the kernel's instructions and r/o data
//   data..KERNBASE+physlimit: mapped to V2P(data)..physlimit,
//                                  rw data + free physical memory
//   0xfe000000..0: mapped direct (devices such as ioapic)
//
// the kernel allocates physical memory for its heap and for user memory
// between V2P(end) and the end of physical memory (physlimit)
// (directly addressable from end..P2V(physlimit)).

// This table defines the kernel's mappings, which are present in
// every process's page table.
struct kmap {
  void *virt;
  uint phys_start;
  uint phys_end;
  int perm;
};

// boot discovers mmio ranges before sealing the shared supervisor tables
static struct kmap io[64];
static uint iomaps;
static uptr iobase = KSTACK_END;

void *
iomap(uint pa, uint bytes)
{
  uint off = pa & (PGSIZE-1);
  uint start = pa - off, size;
  struct kmap *k;

  if(!bytes || pa < physlimit || bytes > 0x100000 || bytes > ~0U - pa)
    return 0;
  size = PGROUNDUP(off + bytes);
  if(size > ~0U - start)
    return 0;
  for(k = io; k < io + iomaps; k++)
    if(pa >= k->phys_start && pa + bytes <= k->phys_end)
      return (char*)k->virt + pa - k->phys_start;
  if(kmapsealed || iomaps == NELEM(io) || size > FB_VIRT - iobase ||
     mappages(kpgdir, (void*)iobase, size, start, PTE_W|PTE_PWT|PTE_PCD) < 0)
    return 0;
  io[iomaps++] = (struct kmap){ (void*)iobase, start, start+size, PTE_W|PTE_PWT|PTE_PCD };
  iobase += size;
  return (void*)(iobase - size + off);
}

// set up kernel part of a page table
pde_t*
setupkvm(void)
{
  pde_t *pgdir;
  struct kmap *k;
  struct kmap kmap[] = {
   { (void*)KERNVIRT, 0,             EXTMEM,    PTE_W}, // I/O space
   { (void*)KERNLINK, V2P(KERNLINK), V2P(data), 0},     // kern text+rodata
   { (void*)data,     V2P(data),     physlimit,   PTE_W}, // kern data+memory
   { (void*)MMIOVIRT(DEVSPACE), DEVSPACE, 0,    PTE_W|PTE_PCD|PTE_PWT}, // more devices
  };

  if((pgdir = (pde_t*)kalloc()) == 0)
    return 0;
  memset(pgdir, 0, PGSIZE);
  if(kpgdir){
    KASSERT(kmapsealed);
    kmapattach(pgdir, kpgdir);
    return pgdir;
  }
  if (physlimit > PHYSTOP || P2V(physlimit) > (void*)IO_VIRT)
    panic("physical memory overlaps MMIO");
  for(k = kmap; k < &kmap[NELEM(kmap)]; k++)
    if(mappages(pgdir, k->virt, k->phys_end - k->phys_start,
                (uint)k->phys_start, k->perm) < 0) {
      freevm(pgdir);
      return 0;
    }
  if(fb_map(pgdir) < 0){
    freevm(pgdir);
    return 0;
  }
  kstackattach(pgdir);
  return pgdir;
}

// allocate one page table for the machine for the kernel address
// space for scheduler processes
void
kvmalloc(void)
{
  kpgdir = setupkvm();
  if(!kpgdir)
    panic("cannot map kernel");
  switchkvm();
}

/* all pci and acpi mappings must exist before the first process */
void
kvmseal(void)
{
  KASSERT(kpgdir && !kmapsealed);
  kmapsealed = 1;
}

// Switch h/w page table register to the kernel-only page table,
// for when no process is running
void
switchkvm(void)
{
  lcr3(V2P(kpgdir));   // switch to the kernel page table
}

/* scheduler calls this with interrupts disabled after leaving a process */
void
kguardcpu(void)
{
  struct cpu *c = mycpu();

  c->gdt[SEG_KGUARD] = SEG16(0, &c->kguard, sizeof(c->kguard)-1, 0);
  loadgs(SEG_KGUARD << 3);
}

// Switch TSS and h/w page table to correspond to process p.
void
switchuvm(struct proc *p)
{
  if(p == 0)
    panic("switchuvm: no process");
  if(p->kstack == 0)
    panic("switchuvm: no kstack");
  if(p->pgdir == 0)
    panic("switchuvm: no pgdir");

  kstackcheck(p);
  pushcli();
  mycpu()->gdt[SEG_TSS] = SEG16(STS_T32A, &mycpu()->ts,
                                sizeof(mycpu()->ts)-1, 0);
  mycpu()->gdt[SEG_TSS].s = 0;
  mycpu()->ts.ss0 = SEG_KDATA << 3;
  mycpu()->ts.esp0 = (uint)p->kstack + KSTACKSIZE;
  // setting iopl 0 in eflags and iomb beyond the tss segment limit
  // forbids i o instructions e g inb and outb from user space
  mycpu()->ts.iomb = (ushort) 0xFFFF;
  ltr(SEG_TSS << 3);
  lcr3(V2P(p->pgdir));  // switch to processs address space
  mycpu()->gdt[SEG_KGUARD] = SEG16(0, &p->kguard, sizeof(p->kguard)-1, 0);
  loadgs(SEG_KGUARD << 3);
  popcli();
}

// Load the initcode into address 0 of pgdir.
// sz must be less than a page
void
inituvm(pde_t *pgdir, char *init, uint sz)
{
  char *mem;

  if(sz >= PGSIZE)
    panic("inituvm: more than a page");
  mem = kalloc();
  memset(mem, 0, PGSIZE);
  mappages(pgdir, 0, PGSIZE, V2P(mem), PTE_W|PTE_U);
  memmove(mem, init, sz);
}

// load a program segment into pgdir addr must be page aligned
// and the pages from addr to addr+sz must already be mapped.
int
loaduvm(pde_t *pgdir, char *addr, struct inode *ip, uint offset, uint sz)
{
  uint i, pa, n;
  pte_t *pte;

  if((uptr)addr % PGSIZE || (uptr)addr >= KERNBASE ||
     sz > KERNBASE-(uptr)addr || offset > ip->size || sz > ip->size-offset)
    return -1;
  for(i = 0; i < sz; i += PGSIZE){
    pte = walkpgdir(pgdir, addr+i, 0);
    if(!pte || (*pte & (PTE_P | PTE_U | PTE_DEVICE)) != (PTE_P | PTE_U))
      return -1;
    pa = PTE_ADDR(*pte);
    if(sz - i < PGSIZE)
      n = sz - i;
    else
      n = PGSIZE;
    if(readi(ip, P2V(pa), offset+i, n) != n)
      return -1;
  }
  return 0;
}

// allocate page tables and physical memory to grow process from oldsz to
// newsz, which need not be page aligned.  Returns new size or 0 on error.
int
allocuvm(pde_t *pgdir, uint oldsz, uint newsz)
{
  char *mem;
  uint a;

  if(newsz > FB_USER)
    return 0;
  if(newsz < oldsz)
    return oldsz;

  a = PGROUNDUP(oldsz);
  for(; a < newsz; a += PGSIZE){
    mem = kalloc();
    if(mem == 0){
      deallocuvm(pgdir, newsz, oldsz);
      return 0;
    }
    memset(mem, 0, PGSIZE);
    if(mappages(pgdir, (char*)(uptr)a, PGSIZE, V2P(mem), PTE_W|PTE_U) < 0){
      deallocuvm(pgdir, newsz, oldsz);
      kfree(mem);
      return 0;
    }
  }
  return newsz;
}

// deallocate user pages to bring the process size from oldsz to
// newsz oldsz and newsz need not be page aligned nor does newsz
// need to be less than oldsz oldsz can be larger than the actual
// process size returns the new process size
int
deallocuvm(pde_t *pgdir, uint oldsz, uint newsz)
{
  pte_t *pte;
  uint a, pa, entry;
  uint i;

  KASSERT(oldsz <= KERNBASE && newsz <= KERNBASE);
  if(newsz >= oldsz)
    return oldsz;

  a = PGROUNDUP(newsz);
  for(; a  < oldsz; a += PGSIZE){
    pte = walkpgdir(pgdir, (char*)(uptr)a, 0);
    if(!pte)
      a = PGADDR(PDX(a) + 1, 0, 0) - PGSIZE;
    else if((*pte & PTE_P) != 0){
      pa = PTE_ADDR(*pte);
      if(pa == 0)
        panic("kfree");
      char *v = P2V(pa);
      if(!(*pte & PTE_DEVICE))
        kfree(v);
      *pte = 0;
    }
  }
  // release page table pages that lost their last mapping
  for(i = PDX(PGROUNDUP(newsz)); i <= PDX(oldsz-1) && i < PDX(KERNBASE); i++){
    if(!(pgdir[i] & PTE_P))
      continue;
    pte = (pte_t*)P2V(PTE_ADDR(pgdir[i]));
    for(entry = 0; entry < NPTENTRIES; entry++)
      if(pte[entry] & PTE_P)
        break;
    if(entry == NPTENTRIES){
      pgdir[i] = 0;
      kfree((char*)pte);
    }
  }
  return newsz;
}

// free a page table and all the physical memory pages
// in the user part
void
freevm(pde_t *pgdir)
{
  KASSERT(pgdir && pgdir != kpgdir);
  deallocuvm(pgdir, KERNBASE, 0);
  if(kpgdir)
    kmapdetach(pgdir, kpgdir);
  else
    kstackdetach(pgdir);
  for(uint i = 0; i < NPDENTRIES; i++){
    if(pgdir[i] & PTE_P){
      char * v = P2V(PTE_ADDR(pgdir[i]));
      kfree(v);
    }
  }
  kfree((char*)pgdir);
}

// Clear PTE_U on a page. Used to create an inaccessible
// page beneath the user stack
void
clearpteu(pde_t *pgdir, char *uva)
{
  pte_t *pte;

  KASSERT((uptr)uva < KERNBASE);
  pte = walkpgdir(pgdir, uva, 0);
  if(pte == 0)
    panic("clearpteu");
  *pte &= ~PTE_U;
}

// the loader calls this after copying the segment into physical memory
void
userreadonly(pde_t *pgdir, uint start, uint end)
{
  uint va;

  KASSERT(start <= end && end <= KERNBASE);
  for(va = start; va < end; va += PGSIZE){
    pte_t *pte = walkpgdir(pgdir, (char*)(uptr)va, 0);
    if(pte)
      *pte &= ~PTE_W;
  }
}

// Given a parent process's page table, create a copy
// of it for a child
static int
copyrange(pde_t *to, pde_t *from, uint start, uint end, int sparse)
{
  pte_t *pte;
  uint va;
  char *mem;

  KASSERT(start <= end && end <= KERNBASE);
  for(va = start; va < end; va += PGSIZE){
    pte = walkpgdir(from, (void*)(uptr)va, 0);
    if(!pte || !(*pte & PTE_P)){
      if(sparse){
        if(!pte)
          va = PGADDR(PDX(va) + 1, 0, 0) - PGSIZE;
        continue;
      }
      return -1;
    }
    if(*pte & PTE_DEVICE)
      return -1;
    if((mem = kalloc()) == 0)
      return -1;
    memmove(mem, P2V(PTE_ADDR(*pte)), PGSIZE);
    if(mappages(to, (void*)(uptr)va, PGSIZE, V2P(mem), PTE_FLAGS(*pte)) < 0){
      kfree(mem);
      return -1;
    }
  }
  return 0;
}

pde_t*
copyuvm(pde_t *pgdir, uint sz)
{
  pde_t *to = setupkvm();

  if(to && copyrange(to, pgdir, 0, sz, 1) < 0){
    freevm(to);
    return 0;
  }
  return to;
}

uint
usermapend(struct proc *p, uint addr)
{
  struct filemap *m;

  if(addr < p->sz)
    return p->sz;
  if(addr < FILEMAP_BASE || addr >= FB_USER)
    return 0;
  for(m = p->map; m < p->map + FILEMAP_COUNT; m++)
    if(m->length && addr >= m->start && addr - m->start < m->length)
      return m->start + m->length;
  return 0;
}

int
private_map(struct proc *p, struct inode *inode, uint offset, uint length,
            uint bytes, int writable)
{
  struct filemap *m, *slot = 0;
  uint low, rounded, hi, random = 0;

  if(!length || length > FILEMAP_LIMIT || bytes > length ||
     (bytes && (!inode || offset > inode->size || bytes > inode->size-offset)))
    return -P9_EINVAL;
  rounded = PGROUNDUP(length);
  for(m = p->map; m < p->map + FILEMAP_COUNT; m++)
    if(!m->length){
      slot = m;
      break;
    }
  if(!slot)
    return -P9_ENOMEM;
  if(randombytes(&random, sizeof random) < 0)
    random = 0;
  low = execmapfind(p->map, FILEMAP_COUNT, rounded, random);
  if(!low)
    return -P9_ENOMEM;
  hi = low + rounded;
  if(!allocuvm(p->pgdir, low, hi))
    return -P9_ENOMEM;
  if(bytes && loaduvm(p->pgdir, (char*)(uptr)low, inode, offset, bytes) < 0){
    deallocuvm(p->pgdir, hi, low);
    return -P9_EIO;
  }
  if(!writable)
    userreadonly(p->pgdir, low, hi);
  *slot = (struct filemap){ low, length };
  switchuvm(p);
  return low;
}


int
private_unmap(struct proc *p, uint addr, uint length)
{
  if(addr < FILEMAP_BASE || addr >= FB_USER || addr % PGSIZE ||
     !length || length > FB_USER - addr)
    return -P9_EINVAL;
  uint end = addr + PGROUNDUP(length);
  struct filemap *spare = 0, *map = 0;
  for(struct filemap *m = p->map; m < p->map + FILEMAP_COUNT; m++){
    if(!m->length)
      spare = m;
    if(m->length && m->start <= addr && end <= m->start + PGROUNDUP(m->length))
      map = m;
  }
  if(!map)
    return -P9_EINVAL;
  uint start = map->start, last = map->start + map->length;
  if(addr > start && end < last){
    if(!spare)
      return -P9_ENOMEM;
    *spare = (struct filemap){ end, last-end };
  }
  deallocuvm(p->pgdir, end, addr);
  *map = addr > start ? (struct filemap){ start, addr-start } :
         end < last ? (struct filemap){ end, last-end } : (struct filemap){0};
  switchuvm(p);
  return 0;
}

int
private_clone(struct proc *to, struct proc *from)
{
  uint i;

  for(i = 0; i < FILEMAP_COUNT; i++){
    struct filemap m = from->map[i];

    if(m.length && copyrange(to->pgdir, from->pgdir, m.start, m.start + m.length, 0) < 0)
      return -1;
    to->map[i] = m;
  }
  return 0;
}

void
private_reset(struct proc *p)
{
  memset(p->map, 0, sizeof(p->map));
}

int
userpage(pde_t *pgdir, uint addr, int write)
{
  unsigned int need = PTE_P | PTE_U | (write ? PTE_W : 0);
  pte_t *pte;

  if(addr >= KERNBASE
     || (pgdir[PDX(addr)] & (need | PTE_PS)) != need
    )
    return 0;
  pte = walkpgdir(pgdir, (void*)(uptr)addr, 0);
  return pte && (*pte & (need | PTE_DEVICE)) == need;
}

//PAGEBREAK!
// map user virtual address to kernel address
char*
uva2ka(pde_t *pgdir, char *uva)
{
  pte_t *pte;

  if((uptr)uva >= KERNBASE ||
     (pgdir[PDX(uva)] & (PTE_P | PTE_U | PTE_PS)) != (PTE_P | PTE_U))
    return 0;
  pte = walkpgdir(pgdir, uva, 0);
  if(!pte || (*pte & (PTE_P | PTE_U | PTE_DEVICE)) != (PTE_P | PTE_U))
    return 0;
  return (char*)P2V(PTE_ADDR(*pte));
}

//PAGEBREAK!
// blank page
//PAGEBREAK!
// blank page
//PAGEBREAK!
// blank page


void
fbunmapuser(struct proc *p)
{
  if(!p->fbmaplen)
    return;
  deallocuvm(p->pgdir, FB_USER + p->fbmaplen, FB_USER);
  if(p == myproc())
    switchuvm(p);
  if(p->fbmapwrite)
    fbgraphics(-1);
  p->fbmaplen = 0;
  p->fbmapwrite = 0;
}
