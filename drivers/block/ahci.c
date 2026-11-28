/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include "types.h"
#include "defs.h"
#include "disk.h"
#include "memlayout.h"
#include "pci.h"
#include "usbhost.h"

#define MAX_PORTS 32
#define SECTOR 512
#define DMA_PAGE 4096
#define DMA_SECTORS (DMA_PAGE / SECTOR)
#define DMA_ENTRIES (AHCI_BATCH / DMA_SECTORS)
#define START (1U << 0)
#define RECEIVE (1U << 4)
#define RECEIVER_RUNNING (1U << 14)
#define COMMAND_RUNNING (1U << 15)
#define FATAL (0x7dU << 24)

struct dma {
  uint headers[256];
  uchar fis[256];
  uchar command[128];
  uint prdt[DMA_ENTRIES][4];
};

_Static_assert(sizeof(struct dma) <= 4096, "ahci dma area");
_Static_assert(__builtin_offsetof(struct dma, command) == 1280, "ahci command alignment");
_Static_assert(__builtin_offsetof(struct dma, prdt) == 1408, "ahci prdt offset");

struct port {
  volatile uint *reg;
  struct dma *dma;
  uchar *data[DMA_ENTRIES];
  uint sectors, number, cap;
  int lba48, failed;
  uchar flush_command;
};

static struct port ports[MAX_PORTS];
static uint count;

static int
wait_clear(volatile uint *reg, uint mask)
{
  uint i;

  for(i = 0; i < 300; i++){
    for(uint spin = 0; spin < 1024; spin++)
      if(!(*reg & mask))
        return 0;
    usbwait(1);
  }
  return -1;
}

void
ahcifound(const struct pci_device *device)
{
  volatile uint *hba, *reg;
  uint bar, implemented, i;

  bar = pciread(device, 0x24);
  if(!bar || bar == ~0U || (bar & 7)){
    cprintf("ahci: invalid abar 0x%x\n", bar);
    return;
  }
  pci_enable(device, 6);
  hba = iomap(bar & ~15U, 0x1100);
  if(!hba){
    cprintf("ahci: cannot map abar 0x%x\n", bar);
    return;
  }
  if(hba[0x24/4] & 1){
    hba[0x28/4] |= 2;
    for(i = 0; i < 2000 && (hba[0x28/4] & 0x11); i++)
      lapicdelay(1000);
    if(hba[0x28/4] & 0x11){
      cprintf("ahci: bios ownership timeout bohc 0x%x\n", hba[0x28/4]);
      return;
    }
  }
  hba[4/4] = (hba[4/4] & ~2U) | (1U << 31);
  implemented = hba[0xc/4];
  cprintf("ahci: abar 0x%x cap 0x%x implemented 0x%x\n", bar & ~15U, hba[0], implemented);
  for(i = 0; i < 32 && count < MAX_PORTS; i++){
    if(!(implemented & (1U << i)))
      continue;
    reg = hba + (0x100 + 0x80*i)/4;
    ports[count].reg = reg;
    ports[count].cap = hba[0];
    ports[count++].number = i;
    cprintf("ahci: port %d ssts 0x%x sig 0x%x cmd 0x%x\n",
            i, reg[0x28/4], reg[0x24/4], reg[0x18/4]);
  }
}

uint
ahcidisks(void)
{
  return count;
}

static void
prepare(struct port *p, uchar code, uint lba, uint sectors, int write)
{
  struct dma *d = p->dma;
  uchar *fis = d->command;
  memset(fis, 0, sizeof(d->command));
  fis[0] = 0x27;
  fis[1] = 0x80;
  fis[2] = code;
  if(code != 0xec && sectors){
    fis[4] = lba;
    fis[5] = lba >> 8;
    fis[6] = lba >> 16;
    fis[7] = 0x40;
    if(p->lba48)
      fis[8] = lba >> 24;
    else
      fis[7] |= (lba >> 24) & 15;
    fis[12] = sectors;
  }
  uint entries = (sectors + DMA_SECTORS - 1) / DMA_SECTORS;
  d->headers[0] = 5 | (write ? 0x40 : 0) | (entries << 16);
  d->headers[1] = 0;
  d->headers[2] = V2P(fis);
  for(uint i = 0; i < entries; i++){
    uint n = sectors - i*DMA_SECTORS;
    if(n > DMA_SECTORS) n = DMA_SECTORS;
    d->prdt[i][0] = V2P(p->data[i]);
    d->prdt[i][1] = d->prdt[i][2] = 0;
    d->prdt[i][3] = n*SECTOR - 1;
  }
}

static int
submit(struct port *p, uchar code, uint lba, uint sectors, int write)
{
  if(!p->dma || p->failed || sectors > AHCI_BATCH)
    return -1;
  struct dma *d = p->dma;
  volatile uint *r = p->reg;
  uint i;

  if(wait_clear(&r[0x20/4], 0x88) < 0 ||
     wait_clear(&r[0x38/4], 1) < 0)
    goto failed;
  prepare(p, code, lba, sectors, write);
  r[0x10/4] = ~0U;
  __sync_synchronize();
  r[0x38/4] = 1;
  for(i = 0; i < ((code == 0xe7 || code == 0xea) ? 3000000U : 300000U); i++){
    if(r[0x10/4] & FATAL)
      goto failed;
    if(!(r[0x38/4] & 1)){
      __sync_synchronize();
      if(!(r[0x20/4] & 0x89) && *(volatile uint *)&d->headers[1] == sectors*SECTOR)
        return 0;
      goto failed;
    }
    if((i & 1023) == 1023)
      usbwait(1);
  }
failed:
  cprintf("ahci: port %d command 0x%x failed tfd 0x%x is 0x%x serr 0x%x\n",
          p->number, code, r[0x20/4], r[0x10/4], r[0x30/4]);
  // a timed out controller may still own the dma page
  p->failed = 1;
  r[0x18/4] &= ~START;
  if(wait_clear(&r[0x18/4], COMMAND_RUNNING) == 0){
    r[0x18/4] &= ~RECEIVE;
    wait_clear(&r[0x18/4], RECEIVER_RUNNING);
  }
  return -1;
}

uint
ahciprobe(uint index)
{
  if(index >= count)
    return 0;
  struct port *p = &ports[index];
  volatile uint *r = p->reg;
  ushort *identify;

  if(p->failed)
    return 0;
  if(p->dma)
    return p->sectors;
  // wake a staggered spin up port before deciding it is empty
  if(p->cap & (1U << 27))
    r[0x18/4] |= 1U << 1;
  if(r[0x18/4] & (1U << 20))
    r[0x18/4] |= 1U << 2;
  if(!(r[0x28/4] & 15)){
    usbwait(2);
    if(!(r[0x28/4] & 15))
      return 0;
  }
  r[0x18/4] &= ~START;
  if(wait_clear(&r[0x18/4], COMMAND_RUNNING) < 0){
    cprintf("ahci: port %d command engine did not stop\n", p->number);
    return 0;
  }
  r[0x18/4] &= ~RECEIVE;
  if(wait_clear(&r[0x18/4], RECEIVER_RUNNING) < 0){
    cprintf("ahci: port %d receive engine did not stop\n", p->number);
    return 0;
  }
  if((r[0x28/4] & 15) == 3 && r[0x24/4] == 0xeb140101){
    cprintf("ahci: port %d ATAPI optical device not supported\n", p->number);
    return 0;
  }
  p->dma = (struct dma*)kalloc();
  if(!p->dma)
    return 0;
  memset(p->dma, 0, sizeof(*p->dma));
  r[0] = V2P(p->dma->headers);
  r[1] = 0;
  r[2] = V2P(p->dma->fis);
  r[3] = 0;
  r[0x14/4] = 0;
  r[0x30/4] = ~0U;
  r[0x18/4] |= RECEIVE;
  r[0x2c/4] = (r[0x2c/4] & ~0xf00U) | 0x300;
  // reset a connected port whose link or device signature is not ready
  if((r[0x28/4] & 0xf0f) != 0x103 || r[0x24/4] != 0x101 ||
     (r[0x20/4] & 0x88)){
    uint ctl = r[0x2c/4] & ~15U;
    r[0x2c/4] = ctl | 1;
    usbwait(1);
    r[0x2c/4] = ctl;
    for(uint tries = 0; tries < 300 &&
        ((r[0x28/4] & 0xf0f) != 0x103 || (r[0x20/4] & 0x88) ||
         r[0x24/4] == ~0U || !r[0x24/4]); tries++)
      usbwait(1);
  }
  r[0x30/4] = ~0U;
  if((r[0x28/4] & 0xf0f) != 0x103 || r[0x24/4] != 0x101 ||
     (r[0x20/4] & 0x88)){
    cprintf("ahci: port %d unsupported or no ready disk ssts 0x%x sig 0x%x tfd 0x%x\n",
            p->number, r[0x28/4], r[0x24/4], r[0x20/4]);
    return 0;
  }
  for(uint i = 0; i < DMA_ENTRIES; i++){
    p->data[i] = (uchar*)kalloc();
    if(!p->data[i]){
      while(i) kfree((char*)p->data[--i]);
      p->failed = 1;
      return 0;
    }
  }
  r[0x18/4] |= START;
  if(submit(p, 0xec, 0, 1, 0) < 0)
    return 0;
  identify = (ushort*)p->data[0];
  if(!(identify[49] & (1 << 9)) ||
     ((identify[106] & 0xd000) == 0x5000 && (identify[117] != 256 || identify[118])))
    return 0;
  p->lba48 = !!(identify[83] & (1 << 10));
  p->flush_command = (identify[83] & 0xe000) == 0x6000 ? 0xea : 0xe7;
  if(p->lba48)
    p->sectors = identify[102] || identify[103] ? ~0U :
                 (uint)identify[100] | (uint)identify[101] << 16;
  else
    p->sectors = (uint)identify[60] | (uint)identify[61] << 16;
  cprintf("ahci: port %d sd%d %d addressable sectors dma up to %d KiB\n", p->number, index, p->sectors, AHCI_BATCH/2);
  return p->sectors;
}

int
ahcitransfer(uint index, uint lba, uint n, void *buf, int write)
{
  if(index >= count)
    return -1;
  struct port *p = &ports[index];
  uchar code;

  if(p->failed || !p->dma || !n || n > AHCI_BATCH || lba >= p->sectors || n > p->sectors-lba)
    return -1;
  if(write)
    for(uint i = 0; i < n*SECTOR; i += DMA_PAGE){
      uint bytes = n*SECTOR-i;
      memmove(p->data[i/DMA_PAGE], (uchar*)buf+i, bytes > DMA_PAGE ? DMA_PAGE : bytes);
    }
  code = p->lba48 ? (write ? 0x35 : 0x25) : (write ? 0xca : 0xc8);
  if(submit(p, code, lba, n, write) < 0)
    return -1;
  if(!write)
    for(uint i = 0; i < n*SECTOR; i += DMA_PAGE){
      uint bytes = n*SECTOR-i;
      memmove((uchar*)buf+i, p->data[i/DMA_PAGE], bytes > DMA_PAGE ? DMA_PAGE : bytes);
    }
  return 0;
}

int
ahciflush(uint index)
{
  if(index >= count)
    return -1;
  struct port *p = &ports[index];

  return submit(p, p->flush_command, 0, 0, 0);
}
