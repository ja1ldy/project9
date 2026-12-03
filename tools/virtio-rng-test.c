#include "types.h"
static uchar inb(ushort);
static ushort inw(ushort);
static uint inl(ushort);
static void outb(ushort, uchar);
static void outw(ushort, ushort);
static void outl(ushort, uint);
#define P9_VRNG_TEST
#include "../drivers/entropy/virtio_rng.c"
extern int puts(const char *);
extern void abort(void) __attribute__((noreturn));
#define CHECK(x) do { if(!(x)){ puts("virtio rng test failed " #x); abort(); } } while(0)
static uint config[64], pfn, features, length, completion_id, queue_size;
static uchar status;
static int seeded, notifications, delays, timeout, reset_fail, late, reject_ready;
static uchar inb(ushort p){return p == 0x1012 ? status : 0;}
static ushort inw(ushort p){CHECK(p == 0x100c);return queue_size;}
static uint inl(ushort p){CHECK(p == 0x1008);return pfn;}
static void outb(ushort p, uchar v){
  CHECK(p == 0x1012);
  if(v == 0 && reset_fail && notifications) return;
  if(v == 7){
    CHECK(((ushort *)(ring + 16*queue_size))[1] == 0);
    if(reject_ready) return;
  }
  status = v;
  if(!v) pfn = 0;
}
static void outl(ushort p, uint v){
  if(p == 0x1004) features = v;
  else{CHECK(p == 0x1008 && (config[1] & 4));pfn = v;}
}
static void complete(void){
  struct vrng_desc *d = (struct vrng_desc *)ring;
  uint offset = (16*queue_size + 6 + 2*queue_size + PGSIZE - 1) & ~(PGSIZE-1);
  struct vrng_used *used = (struct vrng_used *)(ring + offset);
  uint pos = d->addr_lo - V2P(entropy);
  uint n = length == 31 && d->len == 1 ? 1 : length;
  for(uint i = 0; i < n && i < d->len; i++) entropy[pos+i] = pos+i+1;
  used->elem[(notifications-1) % queue_size].id = completion_id;
  used->elem[(notifications-1) % queue_size].len = n;
  used->idx = notifications;
}
static void outw(ushort p, ushort v){
  CHECK(v == 0);
  if(p == 0x100e) return;
  CHECK(p == 0x1010 && status == 7 && !features && (config[1] & 4));
  CHECK(pfn == V2P(ring)/PGSIZE);
  struct vrng_desc *d = (struct vrng_desc *)ring;
  ushort *avail = (ushort *)(ring + 16*queue_size);
  uint pos = d->addr_lo - V2P(entropy);
  CHECK(pos < 32 && !d->addr_hi && d->len == 32 - pos && d->flags == 2);
  CHECK(avail[0] == 1 && avail[1] == notifications + 1 && avail[2 + notifications % queue_size] == 0);
  notifications++;
  if(timeout || late) return;
  complete();
}
uint pciread(const struct pci_device *d, uint r){(void)d;return config[r/4];}
void pci_write16(const struct pci_device *d, uint r, ushort v){(void)d;CHECK(r == 4);config[1] = v;}
void cprintf(char *s,...){(void)s;}
void lapicdelay(uint n){CHECK(n == 1000);delays++;if(late && delays == 750) complete();}
int randomready(void){return seeded != 0;}
void randomseedtrusted(const uchar input[32]){
  CHECK(!(config[1] & 4) && status == 0);
  for(int i = 0; i < 32; i++) CHECK(input[i] == i+1);
  seeded++;
}
static void reset(void){
  memset(config,0,sizeof config); config[4] = 0x1001;config[11] = 4U<<16;
  pfn = 0; features = 1;status = 0;queue_size = 8;length = 32;completion_id = 0;
  attempted = seeded = notifications = delays = timeout = reset_fail = late = reject_ready = 0;
}
static void clean(void){
  CHECK(!(config[1] & 4));
  for(uint i = 0; i < sizeof entropy; i++) CHECK(!entropy[i]);
}
int main(void){
  struct pci_device d = {0,0x10051af4,0};
  CHECK(VRNG_USED_OFFSET(1024) == 20480 && sizeof ring == 32768);
  reset();vrngfound(&d);CHECK(seeded == 1 && notifications == 1);clean();
  vrng_attach(&d);CHECK(notifications == 1);
  reset();queue_size = 256;vrng_attach(&d);CHECK(seeded == 1);clean();
  reset();queue_size = 512;vrng_attach(&d);CHECK(seeded == 1);clean();
  reset();queue_size = 1024;vrng_attach(&d);CHECK(seeded == 1 && notifications == 1);clean();
  reset();queue_size = 1024;length = 1;vrng_attach(&d);CHECK(seeded && notifications == 32);clean();
  reset();length = 31;vrng_attach(&d);CHECK(seeded && notifications == 2);clean();
  reset();length = 1;vrng_attach(&d);CHECK(seeded && notifications == 32);clean();
  reset();late = 1;vrng_attach(&d);CHECK(seeded && delays == 750);clean();
  reset();reject_ready = 1;vrng_attach(&d);CHECK(!seeded && !notifications);clean();
  reset();length = 0;vrng_attach(&d);CHECK(!seeded && notifications == 1);clean();
  reset();length = 33;vrng_attach(&d);CHECK(!seeded && notifications == 1);clean();
  reset();completion_id = 1;vrng_attach(&d);CHECK(!seeded);clean();
  reset();timeout = 1;vrng_attach(&d);CHECK(!seeded && delays == VRNG_WAIT_MS);clean();
  reset();reset_fail = 1;vrng_attach(&d);CHECK(!seeded && delays == 20);clean();
  reset();queue_size = 2048;vrng_attach(&d);CHECK(!seeded && !notifications);clean();
  reset();queue_size = 0;vrng_attach(&d);CHECK(!seeded && !notifications);clean();
  reset();queue_size = 7;vrng_attach(&d);CHECK(!seeded && !notifications);clean();
  reset();config[11] = 0;vrng_attach(&d);CHECK(!seeded && !attempted);clean();
  puts("virtio rng queue completion timeout reset and invalid device tests passed");return 0;
}
