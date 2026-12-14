/* SPDX-License-Identifier: ISC */
#include "p9.h"
#define LAPIC_VA (VM_BASE+0x10000)
static volatile uint32_t *lapic;
static volatile uint64_t timer_count;
static int timer_ok;
static uint32_t readreg(unsigned r) {return lapic[r/4];}
static void wr(unsigned r,uint32_t v) {lapic[r/4]=v;(void)readreg(0x20);}
static uint64_t rdmsr(unsigned r) {uint32_t a,d;__asm__ volatile("rdmsr":"=a"(a),"=d"(d):"c"(r));return (uint64_t)d<<32|a;}
static void wrmsr(unsigned r,uint64_t v) {__asm__ volatile("wrmsr"::"c"(r),"a"((uint32_t)v),"d"((uint32_t)(v>>32)):"memory");}
void delay_us(unsigned us) {
    uint64_t start=clock_ns();
    for(unsigned i=0;i<20000000;++i) {
        if(clock_ns()-start >= (uint64_t)us*1000) return;
        __asm__ volatile("pause");
    }
}
static int enable(uint64_t addr) {
    uint32_t r[4];cpuid(1,0,r);if(!(r[3]&(1u<<9))) return 0;
    uint64_t msr=rdmsr(0x1b);
    if((msr&0x400) || (msr&UINT64_C(0x000ffffffffff000))!=addr) return 0;
    wrmsr(0x1b,msr|0x800);return 1;
}
static uint64_t lapic_phys;
static void local_setup(void) {
    wr(0x80,0); /* task priority */
    wr(0x320,1u<<16); /* timer */
    uint32_t max=(readreg(0x30)>>16)&255;
    if(max>=4) wr(0x340,1u<<16); /* performance counter */
    if(max>=5) wr(0x330,1u<<16); /* thermal */
    if(max>=6) wr(0x2f0,1u<<16); /* cmci */
    wr(0x350,1u<<16);wr(0x360,1u<<16);wr(0x370,1u<<16);
    wr(0xf0,(readreg(0xf0)&~255u)|0x1ff);
}
int lapic_init(uint64_t addr) {
    if(!addr || !enable(addr) || !vm_map(LAPIC_VA,addr,VM_WRITE|VM_MMIO)) return 0;
    lapic=(volatile uint32_t *)(uintptr_t)LAPIC_VA;lapic_phys=addr;
    local_setup();
    klog("lapic0 at mainbus0: id %u, version 0x%x",readreg(0x20)>>24,readreg(0x30)&255);
    return 1;
}
int lapic_ap_init(void) {if(!lapic || !enable(lapic_phys)) return 0;local_setup();return 1;}
void lapic_irq(void) {if(lapic) {++timer_count;wr(0xb0,0);}}
int lapic_timer_test(void) {
    if(!lapic) return 0;
    uint64_t before=timer_count,start=clock_ns();
    wr(0x3e0,3); /* divide by 16 */
    wr(0x320,64);wr(0x380,1000000);
    __asm__ volatile("sti":::"memory");
    for(unsigned i=0;i<20000000 && timer_count==before;++i) {
        if((i&1023)==0 && clock_ns()-start>UINT64_C(1000000000)) break;
        __asm__ volatile("pause");
    }
    __asm__ volatile("cli":::"memory");
    wr(0x320,1u<<16);wr(0x380,0);
    timer_ok=timer_count>before;return timer_ok;
}
static int icr_ready(void) {
    for(unsigned i=0;i<1000000;++i) {if(!(readreg(0x300)&0x1000)) return 1;__asm__ volatile("pause");}
    return 0;
}
static int send(unsigned id,uint32_t cmd) {
    if(!icr_ready()) return 0;
    wr(0x310,id<<24);wr(0x300,cmd);return icr_ready();
}
int lapic_start(unsigned id) {
    if(!lapic || id>254 || id==(readreg(0x20)>>24)) return 0;
    if(!send(id,0xc500)) return 0; /* INIT assert */
    delay_us(10000);
    if(!send(id,0x8500)) return 0; /* INIT deassert */
    delay_us(10000);
    if(!send(id,0x609)) return 0; /* startup at 0x9000 */
    delay_us(200);
    return 1;
}
void ioapic_probe(void) {
    for(unsigned i=0;i<topology.nioapic;++i) {
        const struct acpi_ioapic *a=&topology.ioapic[i];
        uint64_t va=LAPIC_VA+(i+1)*PAGE_SIZE;
        if(!vm_map(va,a->addr,VM_WRITE|VM_MMIO)) {klog("ioapic%u: mapping failed",i);continue;}
        volatile uint32_t *reg=(volatile uint32_t *)(uintptr_t)va;
        reg[0]=0;uint32_t id=reg[4]>>24;
        reg[0]=1;uint32_t ver=reg[4];
        klog("ioapic%u at mainbus0: id %u, version 0x%x, %u pins, gsi base %u (routing unchanged)",i,id,ver&255,((ver>>16)&255)+1,a->gsi);
    }
}

void scheduler_timer_start(void) {
    if(timer_ok){wr(0x3e0,3);wr(0x320,(1u<<17)|64);wr(0x380,1000000);}
    else out8(0x21,0xfe);
}
void scheduler_timer_stop(void) {
    if(timer_ok){wr(0x320,1u<<16);wr(0x380,0);}else out8(0x21,0xff);
}
