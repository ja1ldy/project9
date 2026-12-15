/* SPDX-License-Identifier: ISC */
#include "p9.h"
#include "storage.h"
/* polled, single command slot, 512 byte logical sectors */
#define AHCI_VA (VM_BASE+0x3000000)
#define DMA_VA (AHCI_VA+0x10000)
#define BULK_PAGES (BLOCK_BULK_SECTORS/8u)
#define BULK_VA (DMA_VA+32u*PAGE_SIZE)
#define PORT_MAX 32u /* one DMA slot per implemented port, including quarantined slots */
struct sata {struct blockdev dev;volatile uint32_t *r;volatile uint8_t *mem;uint64_t pa,bulk_pa[BULK_PAGES];volatile uint8_t *bulk;unsigned lba48,online,flushop;};
static struct sata ports[PORT_MAX];
extern uint64_t pci_ahci_bar(void);
/* Use elapsed time rather than a short CPU-dependent spin limit. The
 * unchanged-clock limit also bounds waits if TSC calibration failed. */
static int wait_bits(volatile uint32_t *r,uint32_t mask,uint32_t value,unsigned ms) {
    uint64_t start=clock_ns(),last=start;
    unsigned stalled=0;
    for(unsigned i=0;;++i) {
        if((*r&mask)==value)return 1;
        if((i&255u)==0) {
            uint64_t now=clock_ns();
            if(now-start>=(uint64_t)ms*1000000u)return 0;
            if(now==last) {if(++stalled>=16384)return 0;}
            else {last=now;stalled=0;}
        }
        __asm__ volatile("pause");
    }
}
static int wait_clear(volatile uint32_t *r,uint32_t mask) {
    return wait_bits(r,mask,0,2000);
}
static int wait_signature(volatile uint32_t *r) {
    uint64_t start=clock_ns(),last=start;unsigned stalled=0;
    for(unsigned i=0;;++i) {
        uint32_t sig=*r;
        if(sig==0x101)return 1;
        if(sig==0xeb140101u || sig==0x96690101u || sig==0xc33c0101u)return 0;
        if((i&255u)==0) {
            uint64_t now=clock_ns();
            if(now-start>=UINT64_C(5000000000))return 0;
            if(now==last) {if(++stalled>=16384)return 0;}
            else {last=now;stalled=0;}
        }
        __asm__ volatile("pause");
    }
}
static int stop(volatile uint32_t *r) {
    r[6]&=~((15u<<28)|1u);(void)r[6];
    if(!wait_clear(r+6,(1u<<15)|1u)) {
        klog("ahci0: command engine stop timeout cmd 0x%x ci 0x%x tfd 0x%x",r[6],r[14],r[8]);return 0;
    }
    r[6]&=~((15u<<28)|16u);(void)r[6];
    if(!wait_clear(r+6,(1u<<14)|16u)) {
        klog("ahci0: FIS engine stop timeout cmd 0x%x ssts 0x%x",r[6],r[10]);return 0;
    }
    return 1;
}
static void fence(void) {__asm__ volatile("mfence":::"memory");}
/* Activate a firmware-disabled or sleeping SATA link before IDENTIFY.
 * Keep the command engine stopped while negotiating the link. FRE must
 * already be enabled so the initial device-to-host register FIS is received. */
static int link_active(volatile uint32_t *r) {
    return (r[10]&0xf0fu)==0x103u;
}
static int link_reset(volatile uint32_t *r) {
    /* Preserve the negotiated speed policy, disable partial/slumber, and
     * hold COMRESET for at least 1 ms. Do not touch DMA pointers here. */
    uint32_t ctl=(r[11]&~0xf0fu)|0x300u;
    r[11]=ctl|1u;(void)r[11];delay_us(10000);
    r[11]=ctl;(void)r[11];
    /* A physically absent port normally remains at DET=0. Wait for a
     * bounded interval before allocating any receive-FIS memory. */
    return wait_bits(r+10,0xf0fu,0x103u,5000);
}

static int command(struct sata *d,unsigned op,uint64_t lba,int ext,unsigned count) {
    unsigned writing=op==0x35 || op==0xca,flush=op==0xe7 || op==0xea;
    volatile uint32_t *r=d->r;volatile uint8_t *m=d->mem;
    if(!d->online || (!flush && (!count || count>BLOCK_BULK_SECTORS || (count>1&&!d->bulk))))return 0;
    unsigned bytes=flush?0:count*512;
    unsigned entries=flush?0:count==1?1:(bytes+4095)/4096;
    if(!wait_clear(r+8,0x88) || r[13] || r[14]) {
        klog("ahci0: command 0x%x not ready tfd 0x%x sact 0x%x ci 0x%x cmd 0x%x",op,r[8],r[13],r[14],r[6]);return 0;
    }
    for(unsigned i=0;i<32;++i)m[i]=0;
    for(unsigned i=0x500;i<0x800;++i)m[i]=0;
    volatile uint32_t *cl=(volatile uint32_t *)(void *)m,*ct=(volatile uint32_t *)(void *)(m+0x500);
    cl[0]=5|(writing?1u<<6:0)|(entries<<16);cl[2]=(uint32_t)(d->pa+0x500);cl[3]=0;
    for(unsigned i=0;i<entries;++i){
        unsigned size=bytes-i*4096;if(size>4096)size=4096;
        ct[32+i*4]=(uint32_t)(count==1?d->pa+0x800:d->bulk_pa[i]);ct[33+i*4]=0;ct[35+i*4]=size-1;
    }
    volatile uint8_t *fis=m+0x500;fis[0]=0x27;fis[1]=0x80;fis[2]=op;
    if(op==0xec)fis[7]=0xa0;
    if(op!=0xec && !flush) {fis[4]=lba;fis[5]=lba>>8;fis[6]=lba>>16;fis[7]=0x40|(ext?0:(lba>>24)&15);if(ext) {fis[8]=lba>>24;fis[9]=lba>>32;fis[10]=lba>>40;}fis[12]=count;if(ext)fis[13]=count>>8;}
    r[4]=~0u;r[12]=~0u;fence();r[14]=1;
    int completed=wait_bits(r+14,1,0,op==0xec?10000:5000);
    fence();
    if(!completed || (r[4]&0x79000000u) || (r[8]&0x21) || cl[1]!=bytes) {
        klog("ahci0: command 0x%x done %u bytes %u ci 0x%x tfd 0x%x is 0x%x serr 0x%x cmd 0x%x",op,(unsigned)completed,cl[1],r[14],r[8],r[4],r[12],r[6]);
        d->online=0;if(op!=0xec)(void)stop(r);return 0;
    }
    return 1;
}
static int sata_read_many(void *arg,uint64_t lba,unsigned count,uint8_t *out) {
    struct sata *d=arg;if(!count || count>BLOCK_BULK_SECTORS || lba>=d->dev.sectors || count>d->dev.sectors-lba)return 0;
    if(!command(d,d->lba48?0x25:0xc8,lba,d->lba48,count))return 0;
    volatile uint8_t *buf=count==1?d->mem+0x800:d->bulk;
    for(unsigned i=0;i<count*512;++i)out[i]=buf[i];
    return 1;
}
static int sata_write_many(void *arg,uint64_t lba,unsigned count,const uint8_t *in) {
    struct sata *d=arg;if(!d->online || !d->flushop || !count || count>BLOCK_BULK_SECTORS || lba>=d->dev.sectors || count>d->dev.sectors-lba || (count>1&&!d->bulk))return 0;
    volatile uint8_t *buf=count==1?d->mem+0x800:d->bulk;
    for(unsigned i=0;i<count*512;++i)buf[i]=in[i];
    return command(d,d->lba48?0x35:0xca,lba,d->lba48,count);
}
static int sata_read(void *arg,uint64_t lba,uint8_t *out){return sata_read_many(arg,lba,1,out);}
static int sata_write(void *arg,uint64_t lba,const uint8_t *in){return sata_write_many(arg,lba,1,in);}
static int sata_flush(void *arg){struct sata *d=arg;return d->flushop&&command(d,d->flushop,0,0,0);}
static void bulk_setup(struct sata *d,struct pmm *p,unsigned slot){
    uint64_t va=BULK_VA+(uint64_t)slot*BULK_PAGES*PAGE_SIZE;unsigned n=0;
    for(;n<BULK_PAGES;++n){uint64_t pa=pmm_alloc(p,0,UINT64_C(0x100000000));if(!pa)break;
        if(!vm_map(va+n*PAGE_SIZE,pa,VM_WRITE)){pmm_free(p,pa);break;}d->bulk_pa[n]=pa;}
    if(n==BULK_PAGES){d->bulk=(volatile uint8_t *)(uintptr_t)va;return;}
    while(n){--n;if(!vm_unmap(va+n*PAGE_SIZE)||!pmm_free(p,d->bulk_pa[n]))halt();}
}
static uint16_t word(struct sata *d,unsigned i) {return d->mem[0x800+i*2]|(uint16_t)d->mem[0x801+i*2]<<8;}
unsigned ahci_probe(struct pmm *p,const struct blockdev **out,unsigned cap) {
    uint64_t bar=pci_ahci_bar();if(!bar){klog("ahci0: no usable PCI AHCI controller");return 0;}
    uint64_t base=bar&~UINT64_C(4095);unsigned offset=bar&4095,mapped=0;
    while(mapped<(offset+0x1100+4095)/4096) {if(!vm_map(AHCI_VA+mapped*PAGE_SIZE,base+mapped*PAGE_SIZE,VM_WRITE|VM_MMIO))break;++mapped;}
    if(mapped!=(offset+0x1100+4095)/4096) {while(mapped)vm_unmap(AHCI_VA+(--mapped)*PAGE_SIZE);return 0;}
    volatile uint32_t *h=(volatile uint32_t *)(uintptr_t)(AHCI_VA+offset);
    klog("ahci0: abar %q cap 0x%x pi 0x%x version 0x%x",bar,h[0],h[3],h[4]);
    if(h[9]&1) {h[10]|=2;if(!wait_clear(h+10,0x11)) {klog("ahci0: bios handoff failed");return 0;}}
    h[1]=(1u<<31)|1;if(!wait_clear(h+1,1)) {klog("ahci0: reset failed");return 0;}h[1]=1u<<31;
    uint32_t pi=h[3];unsigned count=0,allocated=0;
    klog("ahci0: sata controller, polled dma, ports 0x%x",pi);
    /* Scan already-present links first. A wedged unused port must not
     * prevent a connected disk from being probed. */
    uint32_t present=0;
    for(unsigned i=0;i<32;++i)if((pi&(1u<<i)) && (h[0x40+i*0x20+10]&15u)==3)present|=1u<<i;
    for(unsigned pass=0;pass<2;++pass)for(unsigned i=0;i<32 && allocated<PORT_MAX && count<cap;++i) {
        if(!(pi&(1u<<i)) || (!!(present&(1u<<i)) != (pass==0)))continue;
        volatile uint32_t *r=h+0x40+i*0x20;
        /* the signature arrives in the first received register fis */
        klog("ahci0: port %u probe ssts 0x%x sig 0x%x cmd 0x%x tfd 0x%x",i,r[10],r[9],r[6],r[8]);
        if(!stop(r)) {klog("ahci0: port %u stop failed",i);continue;}
        /* Power and link negotiation need no DMA buffers. Disable automatic
         * link power management for this polling driver. */
        uint32_t cmd=r[6]&~((15u<<28)|(3u<<26));
        if(h[0]&(1u<<27))cmd|=2u;
        if(cmd&(1u<<20))cmd|=4u;
        r[6]=cmd;(void)r[6];
        r[11]=(r[11]&~0xf0fu)|0x300u;(void)r[11];
        if(!link_active(r)) {
            r[6]=cmd|(1u<<28);(void)r[6];
            if(!link_reset(r)) {
                klog("ahci0: port %u no active link (ssts 0x%x serr 0x%x)",i,r[10],r[12]);continue;
            }
        }
        uint64_t pa=pmm_alloc(p,0,UINT64_C(0x100000000));if(!pa)break;
        uint64_t va=DMA_VA+allocated*PAGE_SIZE;if(!vm_map(va,pa,VM_WRITE)) {pmm_free(p,pa);break;}
        struct sata *d=&ports[allocated++];d->r=r;d->pa=pa;d->mem=(volatile uint8_t *)(uintptr_t)va;d->online=1;
        for(unsigned j=0;j<4096;++j)d->mem[j]=0;
        r[0]=(uint32_t)pa;r[1]=0;r[2]=(uint32_t)(pa+0x400);r[3]=0;r[5]=0;r[4]=~0u;r[12]=~0u;
        /* Power up staggered-spinup/cold-presence ports where supported,
         * request active interface power state, then enable FIS receive. */
        cmd=r[6]&~((15u<<28)|(3u<<26));
        fence();r[6]=cmd|16u;(void)r[6];
        if(!wait_bits(r+6,1u<<14,1u<<14,2000)) {
            klog("ahci0: port %u FIS receive start timeout cmd 0x%x",i,r[6]);goto reject;
        }
        if(!link_active(r) || !wait_signature(r+9) || !wait_clear(r+8,0x88)) {
            klog("ahci0: port %u negotiating SATA link",i);
            if(!link_reset(r)) {
                klog("ahci0: port %u no active link (ssts 0x%x serr 0x%x)",i,r[10],r[12]);goto reject;
            }
        }
        if(!wait_signature(r+9) || !wait_clear(r+8,0x88)) {
            klog("ahci0: port %u signature 0x%x ssts 0x%x tfd 0x%x",i,r[9],r[10],r[8]);goto reject;
        }
        klog("ahci0: port %u sata signature 0x%x",i,r[9]);
        r[4]=~0u;r[12]=~0u;fence();r[6]=(r[6]&~((15u<<28)|(1u<<24)))|1u;(void)r[6];
        if(!wait_bits(r+6,1u<<15,1u<<15,2000)) {
            klog("ahci0: port %u command engine start timeout cmd 0x%x",i,r[6]);goto reject;
        }
        if(!command(d,0xec,0,0,1)) {
            klog("ahci0: port %u identify failed tfd 0x%x is 0x%x serr 0x%x",i,r[8],r[4],r[12]);goto reject;
        }
        klog("ahci0: port %u identify words 49 0x%x 83 0x%x 106 0x%x",i,(unsigned)word(d,49),(unsigned)word(d,83),(unsigned)word(d,106));
        if((word(d,49)&0x300)!=0x300) {klog("ahci0: port %u lacks LBA/DMA",i);goto reject;}
        if((word(d,106)&0xd000)==0x5000 && ((uint32_t)word(d,117)|((uint32_t)word(d,118)<<16))!=256) {klog("ahci0: port %u unsupported logical sector size",i);goto reject;}
        d->lba48=(word(d,83)&0xc400)==0x4400;uint64_t sectors=0;
        if(d->lba48)for(unsigned j=0;j<4;++j)sectors|=(uint64_t)word(d,100+j)<<(16*j);
        else sectors=word(d,60)|(uint32_t)word(d,61)<<16;
        if(!sectors || sectors>(d->lba48?UINT64_C(0x1000000000000):UINT64_C(0x10000000))) {klog("ahci0: port %u invalid capacity %q",i,sectors);goto reject;}
        uint16_t features=word(d,83);d->flushop=(features&0xc000)==0x4000?(d->lba48 && (features&0x2000)?0xea:(features&0x1000)?0xe7:0):0;
        bulk_setup(d,p,allocated-1);
        d->dev=(struct blockdev){sectors,sata_read,d,d->flushop?sata_write:0,d->flushop?sata_flush:0,d->bulk?sata_read_many:0,d->bulk&&d->flushop?sata_write_many:0};out[count]=&d->dev;klog("sd%u at ahci0 port %u: %q MiB, dma",count,i,sectors/2048);++count;
        continue;
 reject:
        d->online=0;
        /* never release dma memory while the controller might still own it */
        if(stop(r)) {r[0]=0;r[1]=0;r[2]=0;r[3]=0;if(!vm_unmap(va) || !pmm_free(p,pa)) halt();--allocated;}
        else klog("ahci0: port %u dma memory retained after stop failure",i);
    }
    klog("ahci0: %u disk(s) attached",count);
    return count;
}
