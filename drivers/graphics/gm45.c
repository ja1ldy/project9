/* SPDX-License-Identifier: ISC */
#include "p9.h"
#include "fb.h"

#define GM45_VA (VM_BASE+0x3800000)
#define REG_BYTES 0x80000u
#define GTT_BYTES 0x20000u
#define APERTURE_BYTES 0x8000000u
#define ENABLE (1u<<31)
#define PANEL_W 1366u
#define PANEL_H 768u
#define PANEL_PITCH ((PANEL_W*4u+63u)&~63u)
#define LVDS 0x61180u
#define PFIT 0x61230u
#define PGTBL 0x2020u
#define DPFC 0x3208u
#define CURSOR_A 0x70080u
#define CURSOR_B 0x700c0u
#define HTOTAL 0x60000u
#define VTOTAL 0x6000cu
#define SOURCE 0x6001cu
#define PIPECONF 0x70008u
#define FRAME 0x70040u
#define PLANE 0x70180u
#define LINEOFF 0x70184u
#define STRIDE 0x70188u
#define SURFACE 0x7019cu
#define TILEOFF 0x701a4u
#define LIVE 0x701acu
#define PIPE_STEP 0x1000u
#define FORMAT_MASK (15u<<26)
#define XRGB (6u<<26)
#define PIPE_MASK (3u<<24)
#define TILED (1u<<10)

#ifdef P9_GM45_TEST
extern uint32_t gm45_test_cfg(unsigned,unsigned);
extern uint32_t gm45_test_read(unsigned);
extern void gm45_test_write(unsigned,uint32_t);
static uint32_t cfg(unsigned slot,unsigned reg){return gm45_test_cfg(slot,reg);}
static uint32_t rd(unsigned reg){return gm45_test_read(reg);}
static void wr(unsigned reg,uint32_t v){gm45_test_write(reg,v);}
#else
static uint32_t cfg(unsigned slot,unsigned reg) {
    uint32_t old=in32(0xcf8);
    out32(0xcf8,0x80000000u|(slot<<11)|reg);
    uint32_t v=in32(0xcfc);out32(0xcf8,old);return v;
}
static uint32_t rd(unsigned reg) {
    return *(volatile uint32_t *)(uintptr_t)(GM45_VA+reg);
}
static void wr(unsigned reg,uint32_t v) {
    *(volatile uint32_t *)(uintptr_t)(GM45_VA+reg)=v;(void)rd(reg);
}
#endif

static int outside_ram(const struct boot_info *info,uint64_t base,uint64_t bytes) {
    if(info->incomplete || info->count>P9_MAP_MAX || base<0x200000 || !bytes || base>UINT64_MAX-bytes)return 0;
    for(unsigned i=0;i<info->count;++i) {
        const struct memory_range *r=&info->map[i];
        if(r->type==1 && r->length && r->base<base+bytes &&
           (r->length>UINT64_MAX-r->base || r->base+r->length>base))return 0;
    }
    return 1;
}
static int map_regs(uint64_t base,unsigned *count) {
    for(*count=0;*count<(REG_BYTES+GTT_BYTES)/PAGE_SIZE;++*count) {
        uint64_t off=(uint64_t)*count*PAGE_SIZE;
        uint64_t pa=base+(off<REG_BYTES?off:0x200000+off-REG_BYTES);
        if(!vm_map(GM45_VA+off,pa,VM_WRITE|VM_MMIO))return 0;
    }
    return 1;
}
static void unmap_regs(unsigned n) {
    while(n)vm_unmap(GM45_VA+(uint64_t)--n*PAGE_SIZE);
}
static int next_frame(unsigned pipe) {
    uint32_t frame=rd(FRAME+pipe);
    uint64_t start=clock_ns();
    for(unsigned i=0;i<1000000u;++i) {
        if(rd(FRAME+pipe)!=frame)return 1;
        if(clock_ns()-start>=100000000u)break;
#ifndef P9_GM45_TEST
        __asm__ volatile("pause");
#endif
    }
    return 0;
}

// use only existing contiguous stolen graphics pages
static int backing_ok(const struct boot_info *info,uint32_t surf,uint64_t bytes) {
    uint32_t bsm=cfg(2,0x5c),ggc=cfg(0,0x50)>>16;
    uint32_t stolen=bsm&~0xfffu;
    unsigned gms=(ggc>>4)&15u,ggms=(ggc>>8)&15u;
    uint64_t size=0;
    switch(gms) {
    case 5:size=32;break;
    case 7:size=64;break;
    case 8:size=128;break;
    case 9:size=256;break;
    case 10:size=96;break;
    case 11:size=160;break;
    case 12:size=224;break;
    case 13:size=352;break;
    }
    size*=1024*1024;
    uint64_t table_bytes=ggms==1?0x100000u:ggms==3?0x200000u:0;
    uint32_t table=rd(PGTBL);
    klog("gm45: backing bsm 0x%x ggc 0x%x gms %u ggms %u pgtbl 0x%x",bsm,ggc,gms,ggms,table);
    klog("gm45: backing surface 0x%x bytes %q limit %q",surf,bytes,size);
    if(!size || !stolen || (bsm&0xfffffu) || surf>=size || bytes>size-surf ||
       (uint64_t)stolen+size>UINT64_C(0x100000000)) {
        klog("gm45: backing rejected stolen memory window");
        return 0;
    }
    uint64_t start=(uint64_t)stolen+surf;
    if(!outside_ram(info,start,bytes)) {
        klog("gm45: backing rejected memory map start %p end %p count %u incomplete %u",start,start+bytes,(unsigned)info->count,(unsigned)info->incomplete);
        return 0;
    }
    // gm45 uses the chipset reserved global translation table
    if(!table_bytes || stolen<table_bytes || !outside_ram(info,stolen-table_bytes,table_bytes)) {
        klog("gm45: backing rejected chipset gtt reservation");
        return 0;
    }
    if(table&1) {
        uint64_t legacy_base=table&~0xfffu;
        if(!legacy_base || (legacy_base<start+bytes && legacy_base+table_bytes>start)) {
            klog("gm45: backing rejected page table overlap or zero base %p",legacy_base);
            return 0;
        }
    }
    klog("gm45: chipset gtt reservation %q bytes",table_bytes);
    uint32_t first=rd(REG_BYTES+surf/1024u);
    for(uint64_t off=0;off<bytes;off+=PAGE_SIZE) {
        uint32_t pte=rd(REG_BYTES+(surf+(unsigned)off)/1024u);
        if(!(pte&1) || (pte&0xf0u) || (pte&~0xfffu)!=start+off) {
            klog("gm45: backing rejected gtt page %u pte 0x%x expected %p first 0x%x",(unsigned)(off/PAGE_SIZE),pte,start+off,first);
            return 0;
        }
    }
    klog("gm45: backing verified %u pages",(unsigned)((bytes+PAGE_SIZE-1)/PAGE_SIZE));
    return 1;
}

// preserve firmware clocks and panel power state
int gm45_attach(const struct boot_info *info,struct fb_mode *fb) {
    if(cfg(2,0)!=0x2a428086u)return 0;
    unsigned n=0,pipe=0,plane=0;
    const char *why="unsupported pci resources";
    uint32_t bar=cfg(2,0x10),ap=cfg(2,0x18);
    uint64_t base=bar&~15u,aperture=ap&~15u;
    if((bar&7u)!=4u || (ap&7u)!=4u || cfg(2,0x14) || cfg(2,0x1c) ||
       !(cfg(2,4)&2u) || (base&0x3fffffu) || (aperture&(APERTURE_BYTES-1)) ||
       !outside_ram(info,base,0x400000) || !outside_ram(info,aperture,APERTURE_BYTES) ||
       (base<aperture+APERTURE_BYTES && aperture<base+0x400000))goto fail;
    why="cannot map graphics registers";
    if(!map_regs(base,&n))goto fail;
    uint32_t lvds=rd(LVDS),fit=rd(PFIT);
    pipe=(lvds&(1u<<30))?PIPE_STEP:0;
    unsigned other=pipe^PIPE_STEP;
    unsigned w=(rd(HTOTAL+pipe)&0xfffu)+1,h=(rd(VTOTAL+pipe)&0xfffu)+1;
    uint32_t source=rd(SOURCE+pipe);
    klog("gm45: lvds 0x%x pipe %u timing %ux%u source %ux%u fitter 0x%x",lvds,pipe/PIPE_STEP,w,h,(source>>16)+1,(source&0xffffu)+1,fit);
    why="firmware panel timing is not an active 1366x768 lvds mode";
    if(!(lvds&ENABLE) || !(rd(PIPECONF+pipe)&ENABLE) || (rd(PIPECONF+other)&ENABLE) ||
       w!=PANEL_W || h!=PANEL_H)goto fail;
    why="firmware framebuffer does not match the active scanout";
    if(fb->depth!=32 || fb->red!=16 || fb->green!=8 || fb->blue ||
       source!=((fb->width-1)<<16|(fb->height-1)))goto fail;
    unsigned found=0;
    for(unsigned p=0;p<=PIPE_STEP;p+=PIPE_STEP) {
        uint32_t ctl=rd(PLANE+p);
        if(!(ctl&ENABLE))continue;
        if((ctl&PIPE_MASK)!=(pipe/PIPE_STEP<<24) || found++)goto fail;
        plane=p;
    }
    if(!found)goto fail;
    uint32_t ctl=rd(PLANE+plane),surf=rd(SURFACE+plane),stride=rd(STRIDE+plane);
    if((ctl&FORMAT_MASK)!=XRGB || (ctl&TILED) || (ctl&((1u<<20)|(1u<<15)|(1u<<9))) ||
       (surf&4095u) || rd(LIVE+plane)!=surf || rd(LINEOFF+plane) || rd(TILEOFF+plane) ||
       stride!=fb->pitch || aperture+surf!=fb->base || (rd(DPFC)&ENABLE) ||
       ((rd(CURSOR_A)|rd(CURSOR_B))&63u))goto fail;
    if((fit&ENABLE) && ((fit>>29)&3u)!=pipe/PIPE_STEP)goto fail;
    uint64_t bytes=(uint64_t)PANEL_PITCH*PANEL_H;
    why="insufficient verified firmware graphics backing";
    if(surf>=APERTURE_BYTES || bytes>APERTURE_BYTES-surf) {
        klog("gm45: backing rejected aperture surface 0x%x bytes %q",surf,bytes);
        goto fail;
    }
    if(!backing_ok(info,surf,bytes))goto fail;
    why="no display frame boundary";
    if(!next_frame(pipe))goto fail;
    // disable the plane before changing its source size and stride
    wr(PLANE+plane,ctl&~ENABLE);wr(SURFACE+plane,surf);
    if(!next_frame(pipe))goto restore;
    wr(PFIT,fit&~ENABLE);
    wr(SOURCE+pipe,((PANEL_W-1)<<16)|(PANEL_H-1));
    wr(STRIDE+plane,PANEL_PITCH);
    wr(PLANE+plane,ctl);wr(SURFACE+plane,surf);
    why="native scanout did not latch";
    if(!next_frame(pipe) || rd(SOURCE+pipe)!=((PANEL_W-1)<<16|(PANEL_H-1)) ||
       rd(STRIDE+plane)!=PANEL_PITCH || rd(LIVE+plane)!=surf ||
       !(rd(PLANE+plane)&ENABLE) || (rd(PFIT)&ENABLE))goto restore;
    struct fb_mode native={fb->base,bytes,PANEL_W,PANEL_H,PANEL_PITCH,32,16,8,0};
    why="cannot map native framebuffer";
    if(!fb_attach(&native))goto restore;
    *fb=native;
    unmap_regs(n);
    klog("gm45: native lvds scanout enabled");
    return 1;
restore:
    // restore the firmware scanout before falling back
    wr(PLANE+plane,ctl&~ENABLE);wr(SURFACE+plane,surf);(void)next_frame(pipe);
    wr(SOURCE+pipe,source);wr(PFIT,fit);wr(STRIDE+plane,stride);
    wr(PLANE+plane,ctl);wr(SURFACE+plane,surf);(void)next_frame(pipe);
fail:
    unmap_regs(n);
    klog("gm45: %s; retaining vbe",why);
    return 0;
}
