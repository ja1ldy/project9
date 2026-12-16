/* SPDX-License-Identifier: ISC */
#include "p9.h"
#define WINDOW UINT64_C(0x1ff000)
#define NX (UINT64_C(1)<<63)
static volatile uint64_t *const pt=(volatile uint64_t *)0x93000;
static uint64_t physical_limit, nx;
static unsigned used;
static void invalidate(uintptr_t addr) {
    __asm__ volatile("invlpg (%0)" :: "r"(addr) : "memory");
}
void vm_init(uint32_t flags, unsigned bits) {
    used=0;
    physical_limit=UINT64_C(1)<<bits;
    nx=(flags&P9_BOOT_NX)?NX:0;
    pt[511]=0; invalidate(WINDOW);
}
void vm_guard(uintptr_t addr) {
    if ((addr&4095) || addr>=WINDOW) halt();
    pt[addr/PAGE_SIZE]=0; invalidate(addr);
}
/* BSP-only window. No interrupt handler may use it. */
static void map(uint64_t addr, int write) {
    pt[511]=(addr&~(PAGE_SIZE-1))|1|(write?2:0)|nx;
    invalidate(WINDOW);
}
static void unmap(void) {pt[511]=0;invalidate(WINDOW);}
int phys_read(uint64_t addr, void *buf, size_t n) {
    uint8_t *dst=buf;
    if(addr>=physical_limit || n>physical_limit-addr) return 0;
    while(n) {
        size_t off=addr&4095, count=4096-off;
        if(count>n) count=n;
        map(addr,0);
        volatile const uint8_t *src=(volatile const uint8_t *)(WINDOW+off);
        for(size_t i=0;i<count;++i) dst[i]=src[i];
        unmap(); addr+=count; dst+=count; n-=count;
    }
    return 1;
}
int vm_page_test(uint64_t addr) {
    if(addr>=physical_limit || (addr&4095) || addr<0x200000) return 0;
    map(addr,1);
    volatile uint64_t *page=(volatile uint64_t *)WINDOW;
    for(unsigned i=0;i<512;++i) page[i]=UINT64_C(0x91b7324086daee00)^i;
    int ok=1;
    for(unsigned i=0;i<512;++i) if(page[i]!=(UINT64_C(0x91b7324086daee00)^i)) ok=0;
    for(unsigned i=0;i<512;++i) page[i]=0;
    unmap(); return ok;
}

/* BSP-owned kernel mapping arena. Page tables remain identity mapped. */
#define TABLE_COUNT 32u
#define ADDR_MASK UINT64_C(0x000ffffffffff000)
static uint64_t tables[TABLE_COUNT][512] __attribute__((aligned(4096)));
unsigned vm_tables_used(void) {return used;}
static uint64_t *leaf(uint64_t va, int create) {
    if(va<VM_BASE || va>=VM_END || (va&4095)) return 0;
    uint64_t *t=(uint64_t *)0x90000;
    for(unsigned shift=39;shift>=21;shift-=9) {
        uint64_t *e=&t[(va>>shift)&511];
        if(!(*e&1)) {
            if(!create || used==TABLE_COUNT) return 0;
            uint64_t *new=tables[used++];
            for(unsigned i=0;i<512;++i) new[i]=0;
            *e=(uintptr_t)new|3;
        }
        if(*e&128) return 0;
        t=(uint64_t *)(uintptr_t)(*e&ADDR_MASK);
    }
    return &t[(va>>12)&511];
}
static uint64_t flags_to_pte(unsigned flags) {
    return 1|((flags&VM_WRITE)?2:0)|((flags&VM_EXEC)?0:nx)|((flags&VM_MMIO)?24:0);
}
int vm_map(uint64_t va,uint64_t pa,unsigned flags) {
    if(!vm_valid_mapping(va,pa,flags,physical_limit)) return 0;
    uint64_t *e=leaf(va,1);
    if(!e || (*e&1)) return 0;
    *e=pa|flags_to_pte(flags); invalidate(va);return 1;
}
int vm_lookup(uint64_t va,uint64_t *pa,unsigned *flags) {
    uint64_t *e=leaf(va,0);
    if(!e || !(*e&1)) return 0;
    if(pa) *pa=*e&ADDR_MASK;
    if(flags) *flags=((*e&2)?VM_WRITE:0)|((nx && !(*e&nx))?VM_EXEC:0)|((*e&24)?VM_MMIO:0);
    return 1;
}
int vm_protect(uint64_t va,unsigned flags) {
    uint64_t *e=leaf(va,0);
    if(!e || !(*e&1) || !vm_valid_mapping(va,*e&ADDR_MASK,flags,physical_limit)) return 0;
    /* cache type must not change while a mapping exists */
    if(!!(*e&24)!=!!(flags&VM_MMIO)) return 0;
    *e=(*e&ADDR_MASK)|flags_to_pte(flags);invalidate(va);return 1;
}
int vm_unmap(uint64_t va) {
    uint64_t *e=leaf(va,0);
    if(!e || !(*e&1)) return 0;
    *e=0;invalidate(va);return 1;
}
int vm_dynamic_test(uint64_t pa) {
    uint64_t va=VM_BASE, got=0;unsigned flags=0;
    if(!vm_map(va,pa,VM_WRITE)) return 0;
    volatile uint64_t *p=(volatile uint64_t *)(uintptr_t)va;
    *p=UINT64_C(0xcafe51ab9234feed);
    uint64_t value=0;
    int ok=phys_read(pa,&value,sizeof(value)) && value==*p &&
        vm_lookup(va,&got,&flags) && got==pa && (flags&VM_WRITE) &&
        !vm_map(va,pa,VM_WRITE) && !vm_protect(va,VM_WRITE|VM_EXEC);
    *p=0;
    ok=ok && vm_protect(va,0) && vm_lookup(va,&got,&flags) && !(flags&VM_WRITE) && *p==0;
    return vm_unmap(va) && !vm_lookup(va,0,0) && ok;
}
int vm_bootstrap_exec(uintptr_t addr) {
    if(addr!=0x9000) return 0;
    pt[addr/PAGE_SIZE]=addr|1;invalidate(addr);return 1;
}
