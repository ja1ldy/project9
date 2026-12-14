/* SPDX-License-Identifier: ISC */
#include "p9.h"
#include "storage.h"
/* polled, single command slot, 512 byte logical sectors */
#define AHCI_VA (VM_BASE+0x3000000)
#define DMA_VA (AHCI_VA+0x10000)
#define PORT_MAX 4u
struct sata {struct blockdev dev;volatile uint32_t *r;volatile uint8_t *mem;uint64_t pa;unsigned lba48,online,flushop;};
static struct sata ports[PORT_MAX];
extern uint64_t pci_ahci_bar(void);
static int wait_clear(volatile uint32_t *r,uint32_t mask) {
    uint64_t start=clock_ns();for(unsigned i=0;i<4000000;++i) {if(!(*r&mask))return 1;if((i&1023)==0 && clock_ns()-start>UINT64_C(2000000000))break;__asm__ volatile("pause");}return 0;
}
static int wait_signature(volatile uint32_t *r) {
    uint64_t start=clock_ns();
    for(unsigned i=0;i<4000000;++i) {
        uint32_t sig=*r;
        if(sig==0x101) return 1;
        if(sig==0xeb140101u || sig==0x96690101u || sig==0xc33c0101u) return 0;
        if((i&1023)==0 && clock_ns()-start>UINT64_C(2000000000)) break;
        __asm__ volatile("pause");
    }
    return 0;
}
static int stop(volatile uint32_t *r) {r[6]&=~1u;if(!wait_clear(r+6,1u<<15))return 0;r[6]&=~16u;return wait_clear(r+6,1u<<14);}
static void fence(void) {__asm__ volatile("mfence":::"memory");}
static int command(struct sata *d,unsigned op,uint64_t lba,int ext) {
    unsigned writing=op==0x35 || op==0xca,flush=op==0xe7 || op==0xea;
    volatile uint32_t *r=d->r;volatile uint8_t *m=d->mem;
    if(!d->online || !wait_clear(r+8,0x88) || r[13] || r[14])return 0;
    for(unsigned i=0;i<32;++i)m[i]=0;
    for(unsigned i=0x500;i<0x600;++i)m[i]=0;
    volatile uint32_t *cl=(volatile uint32_t *)(void *)m,*ct=(volatile uint32_t *)(void *)(m+0x500);
    cl[0]=5|(writing?1u<<6:0)|(flush?0:1u<<16);cl[2]=(uint32_t)(d->pa+0x500);cl[3]=0;
    ct[32]=(uint32_t)(d->pa+0x800);ct[33]=0;ct[35]=511;
    volatile uint8_t *fis=m+0x500;fis[0]=0x27;fis[1]=0x80;fis[2]=op;
    if(op!=0xec && !flush) {fis[4]=lba;fis[5]=lba>>8;fis[6]=lba>>16;fis[7]=0x40|(ext?0:(lba>>24)&15);if(ext) {fis[8]=lba>>24;fis[9]=lba>>32;fis[10]=lba>>40;}fis[12]=1;}
    r[4]=~0u;r[12]=~0u;fence();r[14]=1;
    if(!wait_clear(r+14,1) || (r[4]&0x7d000000u) || (r[8]&0x21)) {d->online=0;(void)stop(r);return 0;}
    fence();if(cl[1]!=(flush?0u:512u)) {d->online=0;(void)stop(r);return 0;}return 1;
}
static int sata_read(void *arg,uint64_t lba,uint8_t *out) {
    struct sata *d=arg;if(lba>=d->dev.sectors || !command(d,d->lba48?0x25:0xc8,lba,d->lba48))return 0;
    for(unsigned i=0;i<512;++i)out[i]=d->mem[0x800+i];
    return 1;
}
static int sata_write(void *arg,uint64_t lba,const uint8_t *in) {
    struct sata *d=arg;if(!d->online || !d->flushop || lba>=d->dev.sectors)return 0;
    for(unsigned i=0;i<512;++i)d->mem[0x800+i]=in[i];
    return command(d,d->lba48?0x35:0xca,lba,d->lba48);
}
static int sata_flush(void *arg) {struct sata *d=arg;return d->flushop && command(d,d->flushop,0,0);}
static uint16_t word(struct sata *d,unsigned i) {return d->mem[0x800+i*2]|(uint16_t)d->mem[0x801+i*2]<<8;}
unsigned ahci_probe(struct pmm *p,const struct blockdev **out,unsigned cap) {
    uint64_t bar=pci_ahci_bar();if(!bar)return 0;
    uint64_t base=bar&~UINT64_C(4095);unsigned offset=bar&4095,mapped=0;
    while(mapped<(offset+0x1100+4095)/4096) {if(!vm_map(AHCI_VA+mapped*PAGE_SIZE,base+mapped*PAGE_SIZE,VM_WRITE|VM_MMIO))break;++mapped;}
    if(mapped!=(offset+0x1100+4095)/4096) {while(mapped)vm_unmap(AHCI_VA+(--mapped)*PAGE_SIZE);return 0;}
    volatile uint32_t *h=(volatile uint32_t *)(uintptr_t)(AHCI_VA+offset);
    if(h[9]&1) {h[10]|=2;if(!wait_clear(h+10,0x11)) {klog("ahci0: bios handoff failed");return 0;}}
    h[1]=(1u<<31)|1;if(!wait_clear(h+1,1)) {klog("ahci0: reset failed");return 0;}h[1]=1u<<31;
    uint32_t pi=h[3];unsigned count=0,allocated=0;
    klog("ahci0: sata controller, polled dma");
    for(unsigned i=0;i<32 && allocated<PORT_MAX && count<cap;++i) {
        if(!(pi&(1u<<i)))continue;
        volatile uint32_t *r=h+0x40+i*0x20;
        /* the signature arrives in the first received register fis */
        if((r[10]&15)!=3) continue;
        if(!stop(r)) {klog("ahci0: port %u stop failed",i);continue;}
        uint64_t pa=pmm_alloc(p,0,UINT64_C(0x100000000));if(!pa)break;
        uint64_t va=DMA_VA+allocated*PAGE_SIZE;if(!vm_map(va,pa,VM_WRITE)) {pmm_free(p,pa);break;}
        struct sata *d=&ports[allocated++];d->r=r;d->pa=pa;d->mem=(volatile uint8_t *)(uintptr_t)va;d->online=1;
        for(unsigned j=0;j<4096;++j)d->mem[j]=0;
        r[0]=(uint32_t)pa;r[1]=0;r[2]=(uint32_t)(pa+0x400);r[3]=0;r[5]=0;r[4]=~0u;r[12]=~0u;
        fence();r[6]|=16;
        if(!wait_signature(r+9)) {
            klog("ahci0: port %u signature 0x%x ssts 0x%x tfd 0x%x",i,r[9],r[10],r[8]);goto reject;
        }
        klog("ahci0: port %u sata signature 0x%x",i,r[9]);
        r[6]|=1;
        if(!command(d,0xec,0,0) || (word(d,49)&0x300)!=0x300) {
            klog("ahci0: port %u identify failed tfd 0x%x is 0x%x serr 0x%x",i,r[8],r[4],r[12]);goto reject;
        }
        if((word(d,106)&0xd000)==0x5000 && ((uint32_t)word(d,117)|((uint32_t)word(d,118)<<16))!=256) {goto reject;}
        d->lba48=(word(d,83)&0xc400)==0x4400;uint64_t sectors=0;
        if(d->lba48)for(unsigned j=0;j<4;++j)sectors|=(uint64_t)word(d,100+j)<<(16*j);
        else sectors=word(d,60)|(uint32_t)word(d,61)<<16;
        if(!sectors || sectors>(d->lba48?UINT64_C(0x1000000000000):UINT64_C(0x10000000))) {goto reject;}
        uint16_t features=word(d,83);d->flushop=(features&0xc000)==0x4000?(d->lba48 && (features&0x2000)?0xea:(features&0x1000)?0xe7:0):0;
        d->dev=(struct blockdev){sectors,sata_read,d,d->flushop?sata_write:0,d->flushop?sata_flush:0};out[count]=&d->dev;klog("sd%u at ahci0 port %u: %q MiB, dma",count,i,sectors/2048);++count;
        continue;
 reject:
        d->online=0;
        /* never release dma memory while the controller might still own it */
        if(stop(r)) {r[0]=0;r[1]=0;r[2]=0;r[3]=0;if(!vm_unmap(va) || !pmm_free(p,pa)) halt();--allocated;}
        else klog("ahci0: port %u dma memory retained after stop failure",i);
    }
    return count;
}
