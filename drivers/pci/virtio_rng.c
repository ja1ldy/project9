#include "types.h"
#include "defs.h"
#include "pci.h"
#ifndef P9_VRNG_TEST
#include "x86.h"
#endif
#include "memlayout.h"
#include "mmu.h"
#include "boothw.h"
#define P9_RANDOM_KERNEL
#include "random.h"

#define VRNG_MAX_QUEUE 1024
#define VRNG_ALIGN(n) (((n) + PGSIZE - 1) & ~(PGSIZE - 1))
#define VRNG_USED_OFFSET(n) VRNG_ALIGN(16U * (n) + 6U + 2U * (n))
#define VRNG_RING_BYTES VRNG_ALIGN(VRNG_USED_OFFSET(VRNG_MAX_QUEUE) + 6U + 8U * VRNG_MAX_QUEUE)
#define VRNG_STATUS 18
#define VRNG_ISR 19
#define VRNG_DESC_WRITE 2
#define VRNG_WAIT_MS 2000

struct vrng_desc {
  uint addr_lo, addr_hi, len;
  ushort flags, next;
};
struct vrng_used {
  ushort flags, idx;
  struct { uint id, len; } elem[VRNG_MAX_QUEUE];
};

static uchar ring[VRNG_RING_BYTES] __attribute__((aligned(PGSIZE)));
static uchar entropy[PGSIZE] __attribute__((aligned(PGSIZE)));
static int attempted;

static void
vrng_wipe(void *p, uint n)
{
  volatile uchar *b = p;
  while(n--) *b++ = 0;
}

static void
vrng_attach(const struct pci_device *d)
{
  uint bar = pciread(d, 0x10), offset;
  ushort port, command, count = 0;
  volatile struct vrng_desc *desc;
  volatile ushort *avail;
  volatile struct vrng_used *used;
  int ok = 0, reset = 0;
  uint received = 0, submitted = 0, completed = 0, lastlen = 0;
  uchar status;
  const char *stage = "reset";

  if(attempted || randomready())
    return;
  if(!(bar & 1) || (bar & 0xfffffffcU) < 0x100 ||
     (bar & 0xfffffffcU) > 0xffe0 || (pciread(d, 0x2c) >> 16) != 4)
    return;
  attempted = 1;
  port = bar & 0xfffc;
  command = pciread(d, 4) & 0xffff;
  pci_write16(d, 4, (command | 0x401) & ~4);
  outb(port + VRNG_STATUS, 0);
  for(int i = 0; i < 20; i++){
    if(inb(port + VRNG_STATUS) == 0){ reset = 1; break; }
    lapicdelay(1000);
  }
  if(!reset) goto done;
  stage = "queue setup";
  outb(port + VRNG_STATUS, 1);
  outb(port + VRNG_STATUS, 3);
  outl(port + 4, 0);
  outw(port + 14, 0);
  count = inw(port + 12);
  if(!count || count > VRNG_MAX_QUEUE || (count & (count - 1)) ||
     inl(port + 8) != 0)
    goto done;
  offset = VRNG_USED_OFFSET(count);
  if(offset + 6U + 8U * count > sizeof ring) goto done;
  memset(ring, 0, sizeof ring);
  memset(entropy, 0, sizeof entropy);
  desc = (volatile struct vrng_desc *)ring;
  avail = (volatile ushort *)(ring + 16U * count);
  used = (volatile struct vrng_used *)(ring + offset);
  avail[0] = 1;
  __sync_synchronize();
  stage = "queue address";
  pci_write16(d, 4, command | 0x405);
  outl(port + 8, V2P(ring) / PGSIZE);
  if(inl(port + 8) != V2P(ring) / PGSIZE) goto done;
  stage = "driver status";
  outb(port + VRNG_STATUS, 7);
  if(inb(port + VRNG_STATUS) != 7) goto done;
  stage = "entropy timeout";
  for(int i = 0; i < VRNG_WAIT_MS && received < RANDOM_SEED_BYTES; i++){
    if(submitted == completed){
      desc[0].addr_lo = V2P(entropy + received);
      desc[0].len = RANDOM_SEED_BYTES - received;
      desc[0].flags = VRNG_DESC_WRITE;
      avail[2 + submitted % count] = 0;
      __sync_synchronize();
      avail[1] = ++submitted;
      __sync_synchronize();
      outw(port + 16, 0);
    }
    if(inb(port + VRNG_STATUS) & 0xc0){
      stage = "device failed";
      break;
    }
    if(used->idx != completed){
      __sync_synchronize();
      lastlen = used->elem[completed % count].len;
      if(used->idx != submitted || used->elem[completed % count].id != 0 ||
         !lastlen || lastlen > RANDOM_SEED_BYTES - received){
        stage = "invalid completion";
        break;
      }
      received += lastlen;
      completed++;
    }else
      lapicdelay(1000);
  }
  ok = received == RANDOM_SEED_BYTES;
done:
  status = inb(port + VRNG_STATUS);
  outb(port + VRNG_STATUS, 0);
  reset = 0;
  for(int i = 0; i < 20; i++){
    if(inb(port + VRNG_STATUS) == 0){ reset = 1; break; }
    lapicdelay(1000);
  }
  pci_write16(d, 4, (command | 0x400) & ~4);
  (void)inb(port + VRNG_ISR);
  if(ok && reset && status == 7){
    randomseedtrusted(entropy);
    cprintf("random: seeded from virtio rng\n");
  }else{
    cprintf("random: virtio rng unavailable (%s status 0x%x queue %d submitted %d completed %d bytes %d lastlen %d)\n",
            !reset ? "reset failed" : (ok ? "device status changed" : stage), status, count, submitted, completed, received, lastlen);
  }
  vrng_wipe(entropy, sizeof entropy);
}

void
vrngfound(const struct pci_device *d)
{
  const struct boothw *hw = P2V(BOOTHW_ADDR);
  if(hw->magic == BOOTHW_MAGIC && hw->ram_root_bytes)
    return;
  vrng_attach(d);
}
