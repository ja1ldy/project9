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
#include "../drivers/tty/fb.c"
extern int puts(const char *);
#define CHECK(x) do { if(!(x)){ puts("framebuffer check failed at " #x); abort(); } } while(0)
static uint pixels[2*50*65];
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
  puts("framebuffer glyph dirty spans padding and mirrored pixels passed");
  return 0;
}
