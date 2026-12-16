/* SPDX-License-Identifier: ISC */
#include "p9.h"
#include "fb.h"
#include "term.h"
#include "font10x20.h"
#define FB_VA (VM_BASE+0x1000000)
#define COLS 136u
#define ROWS 51u
static struct fb_mode mode;
static unsigned rows,cols,row,col;
static unsigned pending_wrap,owner;
static struct term term;
static unsigned char cells[ROWS][COLS], palettes[ROWS][COLS];
static unsigned boot_palette;
void fb_boot_palette(int enabled){boot_palette=enabled!=0;term_init(&term,boot_palette?0x1f:7);}
static unsigned blank_attr(void){return boot_palette?7:term_attr(&term);}
static volatile uint8_t *pixels;
static void pixel(unsigned x,unsigned y,int on,unsigned attr) {
    static const uint32_t rgb[16]={0,0x000080,0x008000,0x008080,0x800000,0x800080,0x808000,0xe0e0e0,0x808080,0x0000ff,0x00ff00,0x00ffff,0xff0000,0xff00ff,0xffff00,0xffffff};
    volatile uint8_t *p=pixels+y*mode.pitch+x*(mode.depth/8);
    unsigned color=rgb[on?attr&15:(attr>>4)&7],r=color>>16,g=(color>>8)&255,b=color&255;
    if(mode.depth==32) *(volatile uint32_t *)(void *)p=(r<<mode.red)|(g<<mode.green)|(b<<mode.blue);
    else {p[mode.red/8]=(uint8_t)r;p[mode.green/8]=(uint8_t)g;p[mode.blue/8]=(uint8_t)b;}
}
static void clear_pixels(void){
    for(unsigned y=0;y<mode.height;++y){
        if(mode.depth==32){
            volatile uint32_t *dst=(volatile uint32_t *)(void *)(pixels+y*mode.pitch);
            unsigned count=mode.width;
#if defined(__x86_64__) || defined(__i386__)
            __asm__ volatile("cld; rep stosl":"+D"(dst),"+c"(count):"a"(0):"memory");
#else
            while(count--)*dst++=0;
#endif
        }else for(unsigned x=0;x<mode.width;++x)pixel(x,y,0,7);
    }
}
static void draw(unsigned y,unsigned x,int cursor) {
    unsigned c=cells[y][x];
    // render dec line drawing as connected cell strokes
    unsigned lines=0;
    switch(c){case 179:lines=12;break;case 196:lines=3;break;case 218:lines=10;break;case 191:lines=9;break;case 192:lines=6;break;case 217:lines=5;break;case 195:lines=14;break;case 180:lines=13;break;case 194:lines=11;break;case 193:lines=7;break;case 197:lines=15;break;}
    if(c<32 || c>126)c='?';
    for(unsigned j=0;j<20;++j) {
        unsigned bits=font10x20[c-32][j];
        if(lines){bits=0;if(j==9||j==10){if(lines&1)bits|=0x3f0;if(lines&2)bits|=0x03f;}if((j<=10&&(lines&4))||(j>=9&&(lines&8)))bits|=0x030;}
        /* invert the entire cell, preserving the character under the cursor */
        if(cursor && !term.hidden) bits^=0x3ff;
        for(unsigned i=0;i<10;++i) pixel(x*10+i,y*20+j,bits&(1u<<(9-i)),palettes[y][x]);
    }
}
int fb_attach(const struct fb_mode *m) {
    uint64_t off=0;
    for(;off<m->bytes;off+=PAGE_SIZE) if(!vm_map(FB_VA+off,m->base+off,VM_WRITE|VM_MMIO)) break;
    if(off<m->bytes) {while(off) {off-=PAGE_SIZE;vm_unmap(FB_VA+off);}return 0;}
    mode=*m;
#ifdef P9_FB_TEST
    extern uint8_t fb_test_pixels[];
    pixels=fb_test_pixels;
#else
    pixels=(volatile uint8_t *)(uintptr_t)FB_VA;
#endif
    rows=m->height/20;cols=m->width/10;
    row=col=pending_wrap=owner=0;term_init(&term,boot_palette?0x1f:7);
    clear_pixels();
    for(unsigned y=0;y<rows;++y) for(unsigned x=0;x<cols;++x) {cells[y][x]=' ';palettes[y][x]=blank_attr();}
    draw(0,0,1);return 1;
}
int fb_active(void) {return pixels!=0;}
int fb_cursor_application(void){return term.application;}
int fb_keypad_application(void){return term.keypad;}
static void scroll_region(int direction) {
    unsigned top=term.top,bottom=term_bottom(&term,rows),blank=direction>0?bottom:top;
    if(direction>0){for(unsigned y=top;y<bottom;++y)for(unsigned x=0;x<cols;++x){if(cells[y][x]!=cells[y+1][x]||palettes[y][x]!=palettes[y+1][x]){cells[y][x]=cells[y+1][x];palettes[y][x]=palettes[y+1][x];draw(y,x,0);}}}
    else {for(unsigned y=bottom;y>top;--y)for(unsigned x=0;x<cols;++x){if(cells[y][x]!=cells[y-1][x]||palettes[y][x]!=palettes[y-1][x]){cells[y][x]=cells[y-1][x];palettes[y][x]=palettes[y-1][x];draw(y,x,0);}}}
    for(unsigned x=0;x<cols;++x)if(cells[blank][x]!=' '||palettes[blank][x]!=blank_attr()){cells[blank][x]=' ';palettes[blank][x]=blank_attr();draw(blank,x,0);}
}
static void index_line(int reverse){int direction=term_index(&term,&row,rows,reverse);if(direction)scroll_region(direction);}
static void edit_cell(unsigned y,unsigned x,unsigned sy,unsigned sx){
    if(sy==rows){cells[y][x]=' ';palettes[y][x]=blank_attr();}
    else {cells[y][x]=cells[sy][sx];palettes[y][x]=palettes[sy][sx];}
    draw(y,x,0);
}
int fb_reply_get(void){return owner?-1:term_reply_get(&term);}
void fb_put(char c) {
    if(!pixels || owner) return;
    int esc=term_byte(&term,(unsigned char)c);
    if(esc){
        if(esc==2){draw(row,col,0);int direction=term_move(&term,c,&row,&col,rows,cols);if(direction)scroll_region(direction);if(!(term.private_mode==0&&(c=='m'||c=='n'||c=='c'||c=='g'))&&!(term.private_mode==1&&(c=='h'||c=='l')&&!term.origin))pending_wrap=0;
            term_edit(&term,c,row,col,rows,cols,edit_cell);
            if(c=='J'||c=='K'||c=='X'||(term.private_mode==2&&c=='c'))for(unsigned y=0;y<rows;++y)for(unsigned x=0;x<cols;++x)if(term_erase(&term,c,y,x,row,col)){cells[y][x]=' ';palettes[y][x]=blank_attr();draw(y,x,0);}
            draw(row,col,1);
        }
        return;
    }
    draw(row,col,0);
    if(c=='\b'){if(pending_wrap)pending_wrap=0;else if(col)--col;}
    else if(c=='\r'){col=0;pending_wrap=0;}
    else if(c=='\n'||c=='\v'||c=='\f'){if(term.newline)col=0;pending_wrap=0;index_line(0);}
    else if(c=='\t'){col=term_tab(&term,col,cols,0);pending_wrap=0;}
    else if((unsigned char)c>=32){
        if(pending_wrap){col=0;pending_wrap=0;index_line(0);}
        if(term.insert){struct term t=term;t.a=1;t.private_mode=0;term_edit(&t,'@',row,col,rows,cols,edit_cell);}
        cells[row][col]=term_glyph(&term,(unsigned char)c,1);palettes[row][col]=term_attr(&term);draw(row,col,0);
        if(col+1==cols)pending_wrap=!term.nowrap;else ++col;
    }
    draw(row,col,1);
}

int fb_info(struct p9_fbinfo *out) {
    if(!pixels)return 0;
    *out=(struct p9_fbinfo){mode.width,mode.height,mode.pitch,mode.depth,mode.red,mode.green,mode.blue};return 1;
}
int fb_claim(unsigned pid) {if(!pixels || !pid || owner)return 0;owner=pid;return 1;}
int fb_owned(unsigned pid) {return pid && owner==pid;}
int fb_release(unsigned pid) {
    if(!fb_owned(pid))return 0;
    owner=0;
    clear_pixels();
    for(unsigned y=0;y<rows;++y)for(unsigned x=0;x<cols;++x)draw(y,x,y==row && x==col);
    return 1;
}
/* Preserve the RGBX ABI: clear unused high bytes. For the usual packed
 * depth-24 screen, use a single dword string copy when no masking is needed. */
static void rgb32(volatile uint32_t *dst,const uint32_t *src,unsigned n) {
#if defined(__x86_64__) || defined(__i386__)
    uint32_t upper=0;for(unsigned i=0;i<n;++i)upper|=src[i];
    if(!(upper&0xff000000u)) {
        __asm__ volatile("cld; rep movsl":"+D"(dst),"+S"(src),"+c"(n)::"memory");
        return;
    }
#endif
    for(unsigned i=0;i<n;++i)dst[i]=src[i]&0xffffffu;
}
static int native_rgb(void){return mode.depth==32&&mode.red==16&&mode.green==8&&mode.blue==0;}
static void rgb_row(unsigned x,unsigned y,const uint32_t *src,unsigned n) {
    volatile uint8_t *p=pixels+y*mode.pitch+x*(mode.depth/8);
    if(native_rgb()) {
        rgb32((volatile uint32_t *)(void *)p,src,n);
    } else if(mode.depth==32) {
        volatile uint32_t *d=(volatile uint32_t *)(void *)p;
        for(unsigned i=0;i<n;++i){uint32_t v=src[i];d[i]=((v>>16&255)<<mode.red)|((v>>8&255)<<mode.green)|((v&255)<<mode.blue);}
    } else {
        for(unsigned i=0;i<n;++i,p+=3){uint32_t v=src[i];p[mode.red/8]=v>>16;p[mode.green/8]=v>>8;p[mode.blue/8]=v;}
    }
}
int fb_span(unsigned pid,uint64_t start,const uint32_t *src,unsigned n) {
    uint64_t total=(uint64_t)mode.width*mode.height;
    if(!fb_owned(pid) || start>total || n>total-start || n>1024)return 0;
    while(n){unsigned x=start%mode.width,y=start/mode.width,m=mode.width-x;if(m>n)m=n;rgb_row(x,y,src,m);start+=m;src+=m;n-=m;}
    return 1;
}
int fb_rect(unsigned pid,const struct p9_fbrect *r,const uint32_t *src) {
    if(!fb_owned(pid)||!r->width||!r->height||r->width>P9_FB_RECT_WIDTH||r->height>P9_FB_RECT_ROWS||r->stride<r->width||r->stride>P9_FB_RECT_WIDTH||r->reserved||r->x>=mode.width||r->y>=mode.height||r->width>mode.width-r->x||r->height>mode.height-r->y)return 0;
    if(native_rgb()&&!r->x&&r->width==mode.width&&r->stride==mode.width&&mode.pitch==mode.width*4u)
        rgb32((volatile uint32_t *)(void *)(pixels+r->y*mode.pitch),src,r->width*r->height);
    else for(unsigned j=0;j<r->height;++j)rgb_row(r->x,r->y+j,src+j*r->stride,r->width);
    return 1;
}
