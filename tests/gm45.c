/* SPDX-License-Identifier: ISC */
#include "p9.h"
#include "fb.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#define REG_BYTES 0x80000u
#define GTT_BYTES 0x20000u
#define MMIO 0xf0000000u
#define AP 0xe0000000u
#define STOLEN 0x18000000u
#define ENABLE (1u<<31)
#define PITCH 5504u
#define BYTES (PITCH*768u)
#define SRC ((1024u-1)<<16|(768u-1))
#define NATIVE ((1366u-1)<<16|(768u-1))
static uint32_t regs[(REG_BYTES+GTT_BYTES)/4];
static unsigned maps,writes,frames,fail_map,attach_fail,freeze,fail_latch,attach_calls;
static uint32_t id,ggc;
static const char *backing_reason;
static uint64_t now;
static struct boot_info info;
static struct fb_mode fb;
static uint32_t *reg(unsigned r){assert(r<sizeof regs && !(r&3));return &regs[r/4];}
uint32_t gm45_test_cfg(unsigned slot,unsigned r) {
    if(!slot)return r==0x50?ggc:0;
    switch(r){case 0:return id;case 4:return 2;case 0x10:return MMIO|4;
    case 0x18:return AP|12;case 0x5c:return STOLEN;default:return 0;}
}
uint32_t gm45_test_read(unsigned r) {
    if(r==0x71040 && !freeze)return ++frames;
    return *reg(r);
}
void gm45_test_write(unsigned r,uint32_t v) {
    ++writes;
    if(fail_latch && r==0x6101c && v==NATIVE)return;
    *reg(r)=v;
}
int vm_map(uint64_t va,uint64_t pa,unsigned flags) {
    unsigned off=maps*4096;
    assert(va==VM_BASE+0x3800000+off);
    assert(pa==MMIO+(off<REG_BYTES?off:0x200000+off-REG_BYTES));
    assert(flags==(VM_WRITE|VM_MMIO));
    if(maps==fail_map)return 0;
    ++maps;return 1;
}
int vm_unmap(uint64_t va){assert(maps && va==VM_BASE+0x3800000+(maps-1)*4096);--maps;return 1;}
void klog(const char *fmt,...){if(strstr(fmt,"backing rejected"))backing_reason=fmt;}
uint64_t clock_ns(void){return now+=1000000;}
int fb_attach(const struct fb_mode *m) {
    ++attach_calls;assert(m->base==AP && m->width==1366 && m->height==768 && m->pitch==PITCH && m->bytes==BYTES);
    return !attach_fail;
}
static void reset(void) {
    memset(regs,0,sizeof regs);maps=writes=frames=attach_fail=freeze=fail_latch=attach_calls=0;
    fail_map=~0u;id=0x2a428086;ggc=0x03800000u;now=0;backing_reason=0;
    info=(struct boot_info){0};info.reserved[1]=2;
    info.count=1;info.map[0]=(struct memory_range){0,STOLEN-0x200000u,1,1};
    fb=(struct fb_mode){AP,4096*768,1024,768,4096,32,16,8,0};
    *reg(0x61180)=ENABLE|(1u<<30);*reg(0x61230)=ENABLE|(1u<<29);
    *reg(0x71008)=ENABLE;*reg(0x61000)=1365;*reg(0x6100c)=767;
    *reg(0x6101c)=SRC;*reg(0x71180)=ENABLE|(1u<<24)|(6u<<26);
    *reg(0x71188)=4096;*reg(0x2020)=0;
    for(unsigned off=0;off<BYTES;off+=4096)*reg(REG_BYTES+off/1024)=(STOLEN+off)|1;
}
static void unchanged(void) {
    assert(!maps && fb.width==1024 && fb.pitch==4096);
    assert(*reg(0x6101c)==SRC && *reg(0x71188)==4096 && (*reg(0x61230)&ENABLE) && (*reg(0x71180)&ENABLE));
}
int main(void) {
    reset();assert(gm45_attach(&info,&fb));assert(!maps && writes && attach_calls==1 && fb.width==1366 && fb.pitch==PITCH);
    assert(*reg(0x6101c)==NATIVE && *reg(0x71188)==PITCH && !(*reg(0x61230)&ENABLE));
    reset();id=0x11111234;assert(!gm45_attach(&info,&fb) && !writes);unchanged();
    reset();info.reserved[1]=0;assert(gm45_attach(&info,&fb) && writes && fb.width==1366);
    reset();fail_map=7;assert(!gm45_attach(&info,&fb) && !writes);unchanged();
    reset();*reg(0x61000)=1279;assert(!gm45_attach(&info,&fb) && !writes);unchanged();
    reset();*reg(0x71180)|=1u<<10;assert(!gm45_attach(&info,&fb) && !writes);unchanged();
    reset();*reg(0x70080)=7;assert(!gm45_attach(&info,&fb) && !writes);unchanged();
    reset();*reg(0x3208)=ENABLE;assert(!gm45_attach(&info,&fb) && !writes);unchanged();
    reset();*reg(0x70008)=ENABLE;assert(!gm45_attach(&info,&fb) && !writes);unchanged();
    reset();*reg(REG_BYTES+BYTES/1024-4)=0;assert(!gm45_attach(&info,&fb) && !writes);unchanged();
    assert(backing_reason && strstr(backing_reason,"gtt page"));
    reset();*reg(REG_BYTES+4096/1024)=STOLEN|1;assert(!gm45_attach(&info,&fb) && !writes);unchanged();
    reset();info.map[0].length=STOLEN+4096;assert(!gm45_attach(&info,&fb) && !writes);unchanged();
    assert(backing_reason && strstr(backing_reason,"memory map"));
    reset();*reg(0x2020)=STOLEN|1;assert(!gm45_attach(&info,&fb) && !writes);unchanged();
    assert(backing_reason && strstr(backing_reason,"page table overlap"));
    reset();ggc=0x00800000u;assert(!gm45_attach(&info,&fb) && !writes);unchanged();
    assert(backing_reason && strstr(backing_reason,"chipset gtt reservation"));
    reset();ggc=0x09800000u;assert(!gm45_attach(&info,&fb) && !writes);unchanged();
    assert(backing_reason && strstr(backing_reason,"chipset gtt reservation"));
    reset();info.map[0].length=STOLEN-4096;assert(!gm45_attach(&info,&fb) && !writes);unchanged();
    assert(backing_reason && strstr(backing_reason,"chipset gtt reservation"));
    reset();ggc=0x03000000u;assert(!gm45_attach(&info,&fb) && !writes);unchanged();
    assert(backing_reason && strstr(backing_reason,"stolen memory window"));
    reset();ggc=0x01800000u;assert(gm45_attach(&info,&fb) && attach_calls==1);
    reset();freeze=1;assert(!gm45_attach(&info,&fb) && !writes);unchanged();
    reset();fail_latch=1;assert(!gm45_attach(&info,&fb) && writes && !attach_calls);unchanged();
    reset();attach_fail=1;assert(!gm45_attach(&info,&fb) && writes && attach_calls==1);unchanged();
    puts("gm45: takeover, validation, fallback and rollback passed");
}
