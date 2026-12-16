/* SPDX-License-Identifier: ISC */
#include "p9.h"
#include "fb.h"
#include "term.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#define PITCH 1936u
#define PITCH32 2576u
#define PANEL_PITCH 5632u
_Alignas(4) uint8_t fb_test_pixels[PANEL_PITCH*768+16];
static unsigned mapped,fail_at;
static uint8_t before[sizeof fb_test_pixels];
int vm_map(uint64_t va,uint64_t pa,unsigned flags) {
    assert(va==VM_BASE+0x1000000+(uint64_t)mapped*PAGE_SIZE);
    assert(pa==0xe0000000+(uint64_t)mapped*PAGE_SIZE);
    assert(flags==(VM_WRITE|VM_MMIO));
    if(mapped==fail_at) return 0;
    ++mapped;return 1;
}
int vm_unmap(uint64_t va) {assert(mapped && va==VM_BASE+0x1000000+(uint64_t)(mapped-1)*PAGE_SIZE);--mapped;return 1;}
static void word(uint8_t *p,unsigned v){p[0]=v;p[1]=v>>8;}
static unsigned pixel(unsigned x,unsigned y){return fb_test_pixels[y*PITCH+x*3];}
static void send(const char *s){while(*s)fb_put(*s++);}
static unsigned ink(unsigned col,unsigned row){unsigned n=0;for(unsigned y=row*20;y<(row+1)*20;++y)for(unsigned x=col*10;x<(col+1)*10;++x)n+=pixel(x,y)!=0;return n;}
int main(void) {
    uint8_t p[256]={0};struct fb_mode m;
    word(p,0x91);word(p+16,PITCH);word(p+18,640);word(p+20,400);p[25]=24;p[27]=6;p[31]=p[33]=p[35]=8;p[32]=16;p[34]=8;p[36]=0;p[43]=0xe0;
    assert(fb_parse(p,&m) && m.base==0xe0000000 && m.bytes==PITCH*400);
    p[25]=16;assert(!fb_parse(p,&m));p[25]=24;p[34]=16;assert(!fb_parse(p,&m));p[34]=8;
    word(p+16,1);assert(!fb_parse(p,&m));word(p+16,PITCH);assert(fb_parse(p,&m));
    fail_at=3;assert(!fb_attach(&m) && !mapped && !fb_active());
    fail_at=~0u;memset(fb_test_pixels,0xa5,sizeof fb_test_pixels);
    assert(fb_attach(&m) && fb_active() && mapped==(m.bytes+4095)/4096);
    assert(ink(0,0)==200);
    /* pksh rings BEL at empty-line and history boundaries. */
    assert(term_console_byte(7)==7 && term_console_byte('?')=='?');
    memcpy(before,fb_test_pixels,sizeof before);
    for(unsigned i=0;i<32;++i)fb_put(term_console_byte(7));
    assert(!memcmp(before,fb_test_pixels,sizeof before));
    /* a bell embedded in a CSI must not reset the parser */
    struct term t={0};assert(term_byte(&t,27)==1 && term_byte(&t,'[')==1);
    assert(term_byte(&t,'2')==1 && term_byte(&t,7)==1 && term_byte(&t,'C')==2 && t.a==2);

    fb_put('A');unsigned a=ink(0,0);assert(a>0 && a<200 && ink(1,0)==200);
    fb_put('\b');assert(ink(0,0)==200-a && ink(1,0)==0);
    fb_put('A');assert(ink(0,0)==a && ink(1,0)==200);
    fb_put('\b');assert(ink(1,0)==0);fb_put(' ');assert(ink(0,0)==0);
    fb_put('\r');fb_put('B');unsigned b=ink(0,0);assert(b>0);
    fb_put('\n');fb_put('C');unsigned c=ink(0,1);assert(c>0);
    for(unsigned i=0;i<19;++i)fb_put('\n');
    assert(ink(0,0)==c && ink(0,19)==200);
    for(unsigned y=0;y<400;++y)for(unsigned x=1920;x<PITCH;++x)assert(fb_test_pixels[y*PITCH+x]==0xa5);
    for(unsigned i=PITCH*400;i<sizeof fb_test_pixels;++i)assert(fb_test_pixels[i]==0xa5);
    /* A full line followed by newline must advance exactly one row. */
    for(unsigned i=0;i<20;++i)fb_put('\n');
    for(unsigned i=0;i<64;++i)fb_put('A');
    fb_put('\n');fb_put('B');
    assert(ink(0,18)>20 && ink(63,18)>20 && ink(0,19)>20);
    fb_put('\n');
    for(unsigned i=0;i<64;++i)fb_put('A');
    memcpy(before,fb_test_pixels,sizeof before);fb_put(term_console_byte(7));
    assert(!memcmp(before,fb_test_pixels,sizeof before));
    fb_put('B'); /* implicit wrap */
    assert(ink(0,18)>20 && ink(63,18)>20 && ink(0,19)>20);
    /* CSI clear, position, relative movement and erase */
    const char *seq="\033[2J\033[H";while(*seq)fb_put(*seq++);
    assert(ink(0,0)==200 && ink(0,1)==0);
    seq="\033[2;3HX\033[1D\033[K";while(*seq)fb_put(*seq++);
    assert(ink(2,1)==200 && ink(3,1)==0);
    struct p9_fbinfo info;assert(fb_info(&info) && info.width==640 && info.depth==24);
    uint32_t rgb[]={0x123456,0xabcdef};assert(!fb_span(2,0,rgb,2));assert(fb_claim(2) && !fb_claim(3));
    assert(fb_span(2,639,rgb,2) && !fb_span(3,0,rgb,2) && !fb_span(2,640*400,rgb,1));
    assert(fb_test_pixels[639*3]==0x56 && fb_test_pixels[639*3+1]==0x34 && fb_test_pixels[639*3+2]==0x12);
    assert(fb_test_pixels[PITCH]==0xef && fb_test_pixels[PITCH+1]==0xcd && fb_test_pixels[PITCH+2]==0xab);
    uint32_t rectpix[]={0x112233,0x445566,0,0x778899,0xaabbcc,0};
    struct p9_fbrect rect={5,2,2,2,3,0,0};
    assert(!fb_rect(3,&rect,rectpix) && fb_rect(2,&rect,rectpix));
    assert(fb_test_pixels[2*PITCH+15]==0x33 && fb_test_pixels[2*PITCH+20]==0x44);
    assert(fb_test_pixels[3*PITCH+15]==0x99 && fb_test_pixels[3*PITCH+20]==0xaa);
    memcpy(before,fb_test_pixels,sizeof before);rect.x=639;assert(!fb_rect(2,&rect,rectpix));rect.x=5;rect.height=33;assert(!fb_rect(2,&rect,rectpix));assert(!memcmp(before,fb_test_pixels,sizeof before));
    fb_put('X');assert(fb_test_pixels[PITCH]==0xef);assert(!fb_release(3) && fb_release(2));
    assert(ink(2,1)==200 && fb_test_pixels[1920]==0xa5);
    /* Synthetic VBE 3 mode: use linear rather than banked pitch/masks. */
    p[25]=32;word(p+16,2560);word(p+50,PITCH32);
    p[54]=p[56]=p[58]=8;p[55]=0;p[57]=8;p[59]=16;
    assert(fb_parse(p,&m) && m.pitch==PITCH32 && m.depth==32 && m.red==0 && m.blue==16);
    word(p+50,2559);assert(!fb_parse(p,&m));word(p+50,PITCH32);
    p[58]=4;assert(!fb_parse(p,&m));p[58]=8;
    assert(fb_parse(p,&m));
    /* Reset the fake mapping counter to simulate a new boot. */
    mapped=0;memset(fb_test_pixels,0xa5,sizeof fb_test_pixels);
    assert(fb_attach(&m));fb_put('A');
    memcpy(before,fb_test_pixels,sizeof before);fb_put(term_console_byte(7));
    assert(!memcmp(before,fb_test_pixels,sizeof before));
    unsigned colored=0;
    for(unsigned y=0;y<400;++y) {
        for(unsigned x=0;x<640;++x) {
            const uint8_t *q=fb_test_pixels+y*PITCH32+x*4;
            assert(q[0]==q[1] && q[1]==q[2] && q[3]==0);
            if(q[0]) {assert(q[0]==0xe0);++colored;}
        }
        for(unsigned x=2560;x<PITCH32;++x)assert(fb_test_pixels[y*PITCH32+x]==0xa5);
    }
    assert(colored==a+200);
    /* check every pixel of the full 32-bit cursor cell */
    for(unsigned y=0;y<20;++y) for(unsigned x=10;x<20;++x) {
        const uint8_t *q=fb_test_pixels+y*PITCH32+x*4;
        assert(q[0]==0xe0 && q[1]==0xe0 && q[2]==0xe0 && q[3]==0);
    }
    for(unsigned i=PITCH32*400;i<sizeof fb_test_pixels;++i)assert(fb_test_pixels[i]==0xa5);
    assert(fb_claim(7) && fb_span(7,0,rgb,2));assert(fb_test_pixels[0]==0x12 && fb_test_pixels[1]==0x34 && fb_test_pixels[2]==0x56 && fb_test_pixels[3]==0);
    rect=(struct p9_fbrect){5,2,2,2,3,0,0};assert(fb_rect(7,&rect,rectpix));
    assert(fb_test_pixels[2*PITCH32+20]==0x11 && fb_test_pixels[2*PITCH32+26]==0x66);
    assert(fb_test_pixels[3*PITCH32+20]==0x77 && fb_test_pixels[3*PITCH32+26]==0xcc);
    assert(fb_release(7));
    /* common packed 32-bit BGRX: fast full-width copy and high-byte masking */
    p[55]=16;p[57]=8;p[59]=0;word(p+50,2560);assert(fb_parse(p,&m));
    mapped=0;memset(fb_test_pixels,0xa5,sizeof fb_test_pixels);assert(fb_attach(&m)&&fb_claim(8));
    static uint32_t stripe[640*2];for(unsigned i=0;i<640*2;++i)stripe[i]=0x123456u+i;
    rect=(struct p9_fbrect){0,2,640,2,640,0,0};assert(fb_rect(8,&rect,stripe));
    for(unsigned i=0;i<640*2;++i){uint32_t v;memcpy(&v,fb_test_pixels+2*2560+4*i,4);assert(v==stripe[i]);}
    stripe[639]|=0xa5000000u;assert(fb_rect(8,&rect,stripe));
    uint32_t v;memcpy(&v,fb_test_pixels+2*2560+4*639,4);assert(v==(stripe[639]&0xffffffu));
    assert(fb_release(8));
    /* the gm45 panel must not truncate the console at column 128 */
    word(p+18,1366);word(p+20,768);word(p+16,PANEL_PITCH);word(p+50,PANEL_PITCH);
    assert(fb_parse(p,&m) && m.width==1366 && m.height==768 && m.pitch==PANEL_PITCH);
    mapped=0;memset(fb_test_pixels,0xa5,sizeof fb_test_pixels);
    assert(fb_attach(&m) && fb_info(&info) && info.width==1366 && info.height==768);
    for(unsigned i=0;i<135;++i)fb_put(' ');
    for(unsigned y=0;y<20;++y)for(unsigned x=1350;x<1360;++x)
        assert(fb_test_pixels[y*PANEL_PITCH+x*4]==0xe0);
    assert(fb_claim(9));rect=(struct p9_fbrect){1364,767,2,1,3,0,0};
    assert(fb_rect(9,&rect,rectpix));
    assert(fb_test_pixels[767*PANEL_PITCH+1364*4]==0x33);
    assert(fb_test_pixels[767*PANEL_PITCH+1365*4]==0x66);
    assert(fb_release(9));
    for(unsigned y=0;y<768;++y)for(unsigned x=1366*4;x<PANEL_PITCH;++x)
        assert(fb_test_pixels[y*PANEL_PITCH+x]==0xa5);
    for(unsigned i=PANEL_PITCH*768;i<sizeof fb_test_pixels;++i)assert(fb_test_pixels[i]==0xa5);
    mapped=0;fb_boot_palette(1);assert(fb_attach(&m));
    assert(fb_test_pixels[0]==224 && fb_test_pixels[1]==224 && fb_test_pixels[2]==224);
    assert(fb_test_pixels[40]==0 && fb_test_pixels[41]==0 && fb_test_pixels[42]==0);
    fb_put(' ');fb_boot_palette(0);fb_put(' ');
    assert(fb_test_pixels[0]==128 && fb_test_pixels[40]==0 && fb_test_pixels[41]==0);
    puts("fb: boot palette and normal console transition PASS");
    struct fb_mode vt={.base=0xe0000000,.bytes=PITCH*400,.width=640,.height=400,.pitch=PITCH,.depth=24,.red=16,.green=8,.blue=0};
    mapped=0;assert(fb_attach(&vt));
    send("\033c\033[?25lABC\033[2G\033[@");
    assert(ink(0,0)>0&&ink(1,0)==0&&ink(2,0)>0&&ink(3,0)>0);
    send("\033[P");assert(ink(1,0)>0&&ink(2,0)>0&&ink(3,0)==0);
    send("\033[2;1HZ\033[3;1HY\033[2;1H\033[L");
    assert(ink(0,1)==0&&ink(0,2)>0&&ink(0,3)>0);
    send("\033[M");assert(ink(0,1)>0&&ink(0,2)>0&&ink(0,3)==0);
    send("\033[4;1H\033(0q\033(B");
    assert(ink(0,3)==20);
    send("\033[6;7H\033[6n");const char *reply="\033[6;7R";while(*reply)assert(fb_reply_get()==*reply++);assert(fb_reply_get()==-1);
    send("\033[?1h");assert(fb_cursor_application());send("\033[?1l");assert(!fb_cursor_application());
    send("\033[7;1H\tZ");assert(ink(8,6)>0&&ink(0,6)==0);
    send("\033[8;1H\0337\033[10;10H\0338W");assert(ink(0,7)>0);
    send("\033= ");assert(fb_keypad_application());send("\033>");assert(!fb_keypad_application());
    send("\033[2J\033[1;1HA\033[2;1HB\033[3;1HC\033[4;1HD\033[2;3r\033[3;1H\033D");
    assert(ink(0,0)>0&&ink(0,1)>0&&ink(0,2)==0&&ink(0,3)>0);
    send("\033[5n\033[c");reply="\033[0n\033[?1;0c";while(*reply)assert(fb_reply_get()==*reply++);assert(fb_reply_get()==-1);
    puts("fb: vt100 edits tabs dec graphics cursor state and reports PASS");
    word(p+18,1367);assert(!fb_parse(p,&m));
    puts("fb: gm45 panel geometry console and last pixel PASS");
    puts("fb: VBE linear fields, 24/32-bit pixels, mapping rollback, wrapping, full-cell cursor inversion, scrolling, silent BEL and pitch bounds PASS");
}
