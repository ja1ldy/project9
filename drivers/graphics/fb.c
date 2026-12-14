/* SPDX-License-Identifier: ISC */
#include "p9.h"
#include "fb.h"
#include "term.h"
#include "font10x20.h"
#define FB_VA (VM_BASE+0x1000000)
#define COLS 128u
#define ROWS 51u
static struct fb_mode mode;
static unsigned rows,cols,row,col;
static unsigned pending_wrap,owner;
static struct term term;
static unsigned char cells[ROWS][COLS];
static volatile uint8_t *pixels;
static void pixel(unsigned x,unsigned y,int on) {
    volatile uint8_t *p=pixels+y*mode.pitch+x*(mode.depth/8);
    unsigned v=on?0xe0:0;
    if(mode.depth==32) {
        *(volatile uint32_t *)(void *)p=(v<<mode.red)|(v<<mode.green)|(v<<mode.blue);
    } else {
        p[mode.red/8]=(uint8_t)v;p[mode.green/8]=(uint8_t)v;p[mode.blue/8]=(uint8_t)v;
    }
}
static void draw(unsigned y,unsigned x,int cursor) {
    unsigned c=cells[y][x];if(c<32 || c>126) c='?';
    for(unsigned j=0;j<20;++j) {
        unsigned bits=font10x20[c-32][j];
        /* invert the entire cell, preserving the character under the cursor */
        if(cursor) bits^=0x3ff;
        for(unsigned i=0;i<10;++i) pixel(x*10+i,y*20+j,bits&(1u<<(9-i)));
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
    row=col=pending_wrap=owner=0;term=(struct term){0};
    for(unsigned y=0;y<m->height;++y) for(unsigned x=0;x<m->width;++x) pixel(x,y,0);
    for(unsigned y=0;y<rows;++y) for(unsigned x=0;x<cols;++x) cells[y][x]=' ';
    draw(0,0,1);return 1;
}
int fb_active(void) {return pixels!=0;}
static void scroll(void) {
    /* move logical cells; redraw only changed cells, no reads from MMIO */
    for(unsigned y=0;y+1<rows;++y) for(unsigned x=0;x<cols;++x) {
        unsigned char next=cells[y+1][x];if(cells[y][x]!=next){cells[y][x]=next;draw(y,x,0);}
    }
    row=rows-1;
    for(unsigned x=0;x<cols;++x) if(cells[row][x]!=' ') {cells[row][x]=' ';draw(row,x,0);}
}
void fb_put(char c) {
    if(!pixels || owner) return;
    int esc=term_byte(&term,(unsigned char)c);
    if(esc) {
        if(esc==2) {draw(row,col,0);term_move(&term,c,&row,&col,rows,cols);pending_wrap=0;
            if(c=='J' || c=='K') for(unsigned y=0;y<rows;++y) for(unsigned x=0;x<cols;++x) if(term_erase(&term,c,y,x,row,col)) {cells[y][x]=' ';draw(y,x,0);}
            draw(row,col,1);
        }
        return;
    }
    draw(row,col,0);
    if(c=='\b') {
        if(pending_wrap) pending_wrap=0;
        else if(col) --col;
        else if(row) {--row;col=cols-1;}
    } else if(c=='\r') {col=0;pending_wrap=0;}
    else if(c=='\n') {col=0;pending_wrap=0;++row;}
    else {
        if(pending_wrap) {col=0;++row;pending_wrap=0;}
        if(row==rows) scroll();
        cells[row][col]=(unsigned char)c;draw(row,col,0);
        if(col+1==cols) pending_wrap=1;else ++col;
    }
    if(row==rows) scroll();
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
    for(unsigned y=0;y<mode.height;++y)for(unsigned x=0;x<mode.width;++x)pixel(x,y,0);
    for(unsigned y=0;y<rows;++y)for(unsigned x=0;x<cols;++x)draw(y,x,y==row && x==col);
    return 1;
}
int fb_span(unsigned pid,uint64_t start,const uint32_t *src,unsigned n) {
    uint64_t total=(uint64_t)mode.width*mode.height;
    if(!fb_owned(pid) || start>total || n>total-start || n>1024)return 0;
    for(unsigned i=0;i<n;++i){
        unsigned x=(unsigned)((start+i)%mode.width),y=(unsigned)((start+i)/mode.width);
        volatile uint8_t *p=pixels+y*mode.pitch+x*(mode.depth/8);
        uint32_t rgb=src[i];unsigned r=(rgb>>16)&255,g=(rgb>>8)&255,b=rgb&255;
        if(mode.depth==32)*(volatile uint32_t *)(void *)p=(r<<mode.red)|(g<<mode.green)|(b<<mode.blue);
        else {p[mode.red/8]=r;p[mode.green/8]=g;p[mode.blue/8]=b;}
    }
    return 1;
}
