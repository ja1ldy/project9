/* SPDX-License-Identifier: ISC */
#include "p9.h"
struct tss64 {
    uint32_t reserved0; uint64_t rsp[3], reserved1, ist[7], reserved2;
    uint16_t reserved3, iomap;
} __attribute__((packed));
_Static_assert(sizeof(struct tss64)==104,"amd64 tss");
static struct tss64 tss;
static uint64_t gdt[8] __attribute__((aligned(16)));
static unsigned char dfstack[12288] __attribute__((aligned(4096)));
static unsigned char nmistack[12288] __attribute__((aligned(4096)));
void tss_init(void) {
    struct {uint16_t limit; uint64_t base;} __attribute__((packed)) gdtr={sizeof(gdt)-1,(uintptr_t)gdt};
    vm_guard((uintptr_t)dfstack); vm_guard((uintptr_t)nmistack);
    tss.rsp[0]=0x84000;
    tss.ist[0]=(uintptr_t)(dfstack+sizeof(dfstack));
    tss.ist[1]=(uintptr_t)(nmistack+sizeof(nmistack));
    tss.iomap=sizeof(tss);
    uint64_t base=(uintptr_t)&tss, limit=sizeof(tss)-1;
    gdt[1]=UINT64_C(0x00cf9b000000ffff);
    gdt[2]=UINT64_C(0x00cf93000000ffff);
    gdt[3]=UINT64_C(0x00af9b000000ffff);
    gdt[4]=limit|(base&0xffffff)<<16|UINT64_C(0x89)<<40|((base>>24)&255)<<56;
    gdt[5]=base>>32;
    gdt[6]=UINT64_C(0x00cff3000000ffff);
    gdt[7]=UINT64_C(0x00affb000000ffff);
    __asm__ volatile("lgdt %0; ltr %%ax" :: "m"(gdtr), "a"((uint16_t)0x20):"memory");
}

static struct tss64 ap_tss[P9_CPU_MAX];
static uint64_t ap_gdt[P9_CPU_MAX][6] __attribute__((aligned(16)));
void tss_ap_init(unsigned cpu,uint64_t stack,uint64_t df,uint64_t nmi) {
    struct tss64 *t=&ap_tss[cpu];uint64_t *g=ap_gdt[cpu];
    t->rsp[0]=stack;t->ist[0]=df;t->ist[1]=nmi;t->iomap=sizeof(*t);
    uint64_t base=(uintptr_t)t,limit=sizeof(*t)-1;
    g[1]=UINT64_C(0x00cf9b000000ffff);g[2]=UINT64_C(0x00cf93000000ffff);g[3]=UINT64_C(0x00af9b000000ffff);
    g[4]=limit|(base&0xffffff)<<16|UINT64_C(0x89)<<40|((base>>24)&255)<<56;g[5]=base>>32;
    struct {uint16_t limit;uint64_t base;} __attribute__((packed)) gdtr={sizeof(ap_gdt[0])-1,(uintptr_t)g};
    __asm__ volatile("lgdt %0; ltr %%ax"::"m"(gdtr),"a"((uint16_t)0x20):"memory");
}

void tss_set_rsp0(uint64_t sp) {tss.rsp[0]=sp;}
