/* SPDX-License-Identifier: ISC */
#include "p9.h"
extern const uint8_t ap_start[],ap_end[];
struct ap_slot {uint64_t stack,df,nmi;uint32_t id;unsigned state;};
static struct ap_slot slots[P9_CPU_MAX];
static volatile uint64_t *const mailbox=(volatile uint64_t *)0xa000;
static _Noreturn void ap_entry(uint64_t slot) {
    if(slot==0 || slot>=P9_CPU_MAX) halt();
    struct ap_slot *s=&slots[slot];uint32_t r[4];cpuid(1,0,r);
    if((r[1]>>24)!=s->id) halt();
    tss_ap_init((unsigned)slot,s->stack,s->df,s->nmi);idt_load();
    if(!lapic_ap_init()) halt();
    __atomic_store_n(&s->state,1,__ATOMIC_RELEASE);
    /* no scheduler or interrupt routing yet; AP remains quiescent */
    halt();
}
static uint64_t stack_alloc(struct pmm *p,uint64_t base) {
    /* absent first page is the guard; two mapped pages form the stack */
    uint64_t pages[2]={0};unsigned mapped=0;
    for(unsigned i=0;i<2;++i) {
        pages[i]=pmm_alloc(p,0,UINT64_MAX);
        if(!pages[i] || !vm_map(base+(i+1)*PAGE_SIZE,pages[i],VM_WRITE)) goto fail;
        ++mapped;
        volatile uint64_t *v=(volatile uint64_t *)(uintptr_t)(base+(i+1)*PAGE_SIZE);
        for(unsigned j=0;j<512;++j) v[j]=0;
    }
    return base+3*PAGE_SIZE;
fail:
    for(unsigned i=0;i<mapped;++i) vm_unmap(base+(i+1)*PAGE_SIZE);
    for(unsigned i=0;i<2;++i) if(pages[i]) pmm_free(p,pages[i]);
    return 0;
}
unsigned smp_start(struct pmm *p,uint32_t flags) {
    if(!(flags&P9_BOOT_TSC) || !clock_ns()) {klog("smp: calibrated clock required");return 1;}
    size_t len=(uintptr_t)ap_end-(uintptr_t)ap_start;
    if(!len || len>PAGE_SIZE) return 1;
    volatile uint8_t *dst=(volatile uint8_t *)0x9000;
    for(size_t i=0;i<len;++i) dst[i]=ap_start[i];
    if(!vm_bootstrap_exec(0x9000)) return 1;
    uint32_t r[4];cpuid(1,0,r);unsigned bsp=r[1]>>24,online=1;
    for(unsigned i=0;i<topology.ncpu && online<P9_CPU_MAX;++i) {
        unsigned id=topology.cpu[i].id;
        if(id==bsp) continue;
        if(id>254) {klog("smp: apid %u requires unsupported x2APIC startup",id);continue;}
        struct ap_slot *s=&slots[online];
        uint64_t base=VM_BASE+0x200000+online*0x10000;
        s->id=id;s->stack=stack_alloc(p,base);s->df=stack_alloc(p,base+0x4000);s->nmi=stack_alloc(p,base+0x8000);
        if(!s->stack || !s->df || !s->nmi) {klog("smp: stack allocation failed");break;}
        mailbox[0]=s->stack;mailbox[1]=online;mailbox[2]=(uintptr_t)ap_entry;
        __atomic_thread_fence(__ATOMIC_SEQ_CST);
        if(!lapic_start(id)) {klog("smp: apid %u startup delivery failed",id);break;}
        uint64_t start=clock_ns();
        for(unsigned j=0;j<20000000 && !__atomic_load_n(&s->state,__ATOMIC_ACQUIRE);++j) {
            if((j&1023)==0 && clock_ns()-start>UINT64_C(1000000000)) break;
            __asm__ volatile("pause");
        }
        if(!__atomic_load_n(&s->state,__ATOMIC_ACQUIRE)) {klog("smp: apid %u startup timeout; retaining mailbox and stacks",id);break;}
        klog("cpu%u at mainbus0 apid %u: online, guarded stacks, idle",online,id);++online;
    }
    return online;
}
