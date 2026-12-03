/* Project9 contributions are under ISC. See LICENSE for scope and upstream terms. */
#include "types.h"
extern void abort(void) __attribute__((noreturn));

static inline void
outsl(int port, const void *addr, int count)
{
  (void)port;
  (void)addr;
  (void)count;
  abort();
}

static inline void
insl(int port, void *addr, int count)
{
  (void)port;
  (void)addr;
  (void)count;
  abort();
}

static inline void
outw(ushort port, ushort value)
{
  (void)port;
  (void)value;
  abort();
}

static inline ushort
inw(ushort port)
{
  (void)port;
  abort();
}

#define P9_FB_HOST_TEST
uint physlimit = 256U*1024*1024;
#include "../drivers/graphics/framebuffer/fb.c"
#include "pci.h"
extern int puts(const char *);
#define CHECK(x) do { if(!(x)){ puts("framebuffer check failed at " #x); abort(); } } while(0)
static uint pixels[2*50*65];
static uint wide_pixels[1376*768 + 2];
static uint mapbytes, mapaddr, mapperm;
int mappages(pde_t *pgdir, void *va, uint size, uint pa, int perm){
  (void)pgdir;
  CHECK(pa == 0xc0100000U);
  mapbytes = size; mapaddr = (uint)(uptr)va; mapperm = perm;
  return 0;
}
static int probe_result, probes;
int gm45scanout(const struct pci_device *d, uint pa, uint w, uint h, uint stride){
  CHECK(d && pa == 0xc0100000U && w == 1024 && h == 768 && stride == 4096);
  probes++;
  return probe_result;
}
void cprintf(char *fmt, ...){ (void)fmt; }
static int native_attempts;
void consolefbnative(void){ native_attempts++; }
static void verify(void){
  for(int row=0;row<ROWS;row++) for(int y=0;y<CELL_H;y++){
    uint *p=pixels+(row*CELL_H+y)*pitch;
    for(int x=0;x<PAD_X;x++) CHECK(p[x]==padding[row]);
    for(int col=0;col<COLS;col++) for(int x=0;x<CELL_W;x++){
      struct cell *c=&text[row][col];
      uint bit=spleen[c->ch-' '][y] & (0x8000U>>x);
      CHECK(p[PAD_X+col*CELL_W+x]==(bit?c->fg:c->bg));
    }
    for(int x=PAD_X+COLS*CELL_W;x<width;x++) CHECK(p[x]==padding[row]);
    for(int x=width;x<pitch;x++) CHECK(p[x]==0xabcdef);
  }
}
int main(void){
  struct pci_device gpu = {0x80001000U, 0x2a428086U, 0x030000};
  fb_ready=1; fb_phys=0xc0100000U; width=pitch=1024; height=768;
  fb_backend=FB_MODE_BOCHS; fb_gm45(&gpu); CHECK(!probes && fb_backend==FB_MODE_BOCHS);
  fb_backend=FB_MODE_VBE; fb_ready=0; fb_gm45(&gpu); CHECK(!probes);
  fb_ready=1; fb_gm45(&gpu); CHECK(probes==1 && fb_backend==FB_MODE_VBE);
  probe_result=1; fb_gm45(&gpu); CHECK(probes==2 && fb_backend==FB_MODE_GM45);
  CHECK(fb_phys==0xc0100000U && width==1024 && height==768 && pitch==1024);
  CHECK(!native_attempts);
  struct bootopts opts = {BOOTOPTS_MAGIC, 0, BOOT_LOG_DEFAULT};
  native_requested=bootgm45requested(&opts);
  fb_backend=FB_MODE_BOCHS; fb_gm45(&gpu); CHECK(!native_attempts);
  fb_backend=FB_MODE_VBE; probe_result=0; fb_gm45(&gpu);
  CHECK(!native_attempts && fb_backend==FB_MODE_VBE);
  probe_result=1; fb_gm45(&gpu); CHECK(native_attempts==1 && fb_backend==FB_MODE_GM45);
  opts.flags=BOOT_FB_VESA; native_requested=bootgm45requested(&opts);
  fb_backend=FB_MODE_VBE; fb_gm45(&gpu); CHECK(native_attempts==1 && fb_backend==FB_MODE_GM45);
  width=63;height=48;pitch=65;fb_mem=pixels;mirror=0;
  for(uint i=0;i<NELEM(pixels);i++) pixels[i]=0xabcdef;
  for(int r=0;r<ROWS;r++){
    padding[r]=r+1;
    for(int c=0;c<COLS;c++) text[r][c]=(struct cell){0xffffff,0x112233,'A'+r+c};
  }
  repaint=1;drawrows();verify();
  text[0][1].ch='Z';text[0][2].bg=0x55;padding[1]=0x78;
  repaint=1;drawrows();verify();
  cur_bg=0x99;draw(4,0,'x',0x123456);verify();
  mirror=1;top=24;draw(1,1,'Q',0x112);
  for(int y=0;y<CELL_H;y++) for(int x=0;x<CELL_W;x++){
    uint p=pixels[y*pitch+PAD_X+CELL_W+x];
    CHECK(p==pixels[(y+height)*pitch+PAD_X+CELL_W+x]);
    CHECK(p==(spleen['Q'-' '][y]&(0x8000U>>x)?0x112:cur_bg));
  }
  width=1366;height=768;pitch=1376;mirror=0;fb_mem=wide_pixels+1;
  wide_pixels[0]=wide_pixels[NELEM(wide_pixels)-1]=0xabcdef;
  clear();
  CHECK(COLS==113 && ROWS==32 && PAD_X==5);
  int cols, rows;
  fbtextsize(&cols, &rows); CHECK(cols==113 && rows==32);
  draw(112,31,'Z',0xffffff);
  for(int y=0;y<CELL_H;y++) for(int x=0;x<CELL_W;x++){
    uint p=fb_mem[(31*CELL_H+y)*pitch+PAD_X+112*CELL_W+x];
    CHECK(p==(spleen['Z'-' '][y]&(0x8000U>>x)?0xffffff:cur_bg));
  }
  scroll();drawrows();
  CHECK(text[30][112].ch=='Z' && text[31][112].ch==' ');
  CHECK(wide_pixels[0]==0xabcdef && wide_pixels[NELEM(wide_pixels)-1]==0xabcdef);
  struct fbinfo info;
  CHECK(fbgetinfo(&info)==0 && info.width==1366 && info.height==768 && info.stride==5504);
  CHECK(fb_map(0)==0 && mapaddr==FB_VIRT && mapbytes==5504U*768 && !(mapperm&PTE_U));
  CHECK(fbmapuser(0,5504U*768,0)==0 && mapaddr==FB_USER && mapbytes==5504U*768 && (mapperm&PTE_U) && !(mapperm&PTE_W));
  CHECK(fbmapuser(0,5504U*768+1,1)<0);
  CHECK(fbmapuser(0,5504U*768,1)==0 && (mapperm&PTE_W));
  puts("wide framebuffer console bounds and mapping tests passed");
  puts("framebuffer glyph dirty spans padding and mirrored pixels passed");
  return 0;
}
