/* SPDX-License-Identifier: ISC */
#include "p9.h"
static volatile uint64_t ticks;
static void wait_io(void) {out8(0x80,0);}
static void pic_write(uint16_t p,uint8_t v) {out8(p,v);wait_io();}
void irq_init(void) {
    pic_write(0x21,0xff);pic_write(0xa1,0xff);
    pic_write(0x20,0x11);pic_write(0xa0,0x11);
    pic_write(0x21,32);pic_write(0xa1,40);
    pic_write(0x21,4);pic_write(0xa1,2);
    pic_write(0x21,1);pic_write(0xa1,1);
    pic_write(0x21,0xff);pic_write(0xa1,0xff);
    /* PIT channel 0, mode 2, approximately 100 Hz. */
    out8(0x43,0x34);out8(0x40,11932&255);out8(0x40,11932>>8);
    out8(0x21,0xfe);
}
void irq_dispatch(uint64_t vector) {
    if(vector==64) {lapic_irq();return;}
    if(vector==255) return;
    if(vector<32 || vector>47) {klog("irq: unexpected vector %q",vector);halt();}
    unsigned irq=(unsigned)(vector-32);
    if(irq==7) {out8(0x20,0x0b);if(!(in8(0x20)&0x80)) return;}
    if(irq==15) {out8(0xa0,0x0b);if(!(in8(0xa0)&0x80)) {out8(0x20,0x20);return;}}
    if(irq==0) ++ticks;
    if(irq>=8) out8(0xa0,0x20);
    out8(0x20,0x20);
}
uint64_t timer_ticks(void) {return ticks;}
int timer_test(void) {
    uint64_t start=clock_ns(), initial=ticks;
    __asm__ volatile("sti" ::: "memory");
    for(unsigned i=0;i<20000000 && ticks-initial<3;++i) {
        if((i&1023)==0 && clock_ns()-start>UINT64_C(1000000000)) break;
        __asm__ volatile("pause");
    }
    __asm__ volatile("cli" ::: "memory");
    out8(0x21,0xff);
    return ticks-initial>=3;
}
