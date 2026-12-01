/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */

#include "../drivers/block/disk.c"
void randomevent(unsigned int a,unsigned int b){(void)a;(void)b;}
extern void abort(void) __attribute__((noreturn));
extern int puts(const char *);
#define CHECK(x) do { if(!(x)) { puts("root storage test failed at " #x); abort(); } } while(0)
static uchar sectors[DC_MAX][512];
static uint writes;
void cprintf(char *fmt, ...) { (void)fmt; }
int ataexttransfer(uint id, uint lba, uint n, void *p, int write)
{
  CHECK(!lba && n == 1);
  if(write){ writes++; return -1; }
  memmove(p, sectors[id], 512);
  return 0;
}
int ahcitransfer(uint id, uint lba, uint n, void *p, int write)
{ return ataexttransfer(id+4,lba,n,p,write); }
int usbtransfer(uint id, uint generation, uint lba, uint n, void *p, int write)
{ CHECK(generation == usb_generation[id+DC_USB_BASE]); return ataexttransfer(id+DC_USB_BASE,lba,n,p,write); }

static void
mark(uint id, uint tag, uint first, uint n)
{
  uchar *p = sectors[id];
  p[444] = 0x50; p[445] = 0x39;
  p[446] = 0x80; p[450] = 0x83;
  p[510] = 0x55; p[511] = 0xaa;
  for(uint i=0; i<4; i++){
    p[440+i] = tag >> (8*i);
    p[454+i] = first >> (8*i);
    p[458+i] = n >> (8*i);
  }
  physical[id].sectors = first+n+1;
}
int main(void)
{
  struct boothw hw = {.magic=BOOTHW_MAGIC,.root_tag=0x12345678,
    .root_lba=10240,.root_sectors=131072};
  CHECK(rootdisk(&hw) == DC_MAX);
  mark(0, 7, hw.root_lba, hw.root_sectors);
  mark(DC_USB_BASE,hw.root_tag,hw.root_lba,hw.root_sectors);
  CHECK(rootdisk(&hw) == DC_USB_BASE);
  mark(4,hw.root_tag,hw.root_lba,hw.root_sectors);
  CHECK(rootdisk(&hw) == DC_MAX);
  physical[4].sectors--;
  physical[4].sectors--;
  CHECK(rootdisk(&hw) == DC_USB_BASE);
  physical[DC_USB_BASE].sectors = 0;
  CHECK(rootdisk(&hw) == DC_MAX && writes == 0);
  puts("ROOT STORAGE HOST TESTS PASSED");
  return 0;
}
