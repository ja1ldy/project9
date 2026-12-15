/* SPDX-License-Identifier: ISC */
#include "p9.h"
#include "storage.h"
#define ATA_DATA 0x1f0
#define ATA_STATUS 0x1f7
#define ATA_ALT 0x3f6
struct ata_disk {struct blockdev dev;unsigned unit,lba48,flushop;char model[41];};
static struct ata_disk disks[2];
static uint16_t in16(uint16_t port) {uint16_t v;__asm__ volatile("inw %1,%0":"=a"(v):"Nd"(port));return v;}
static void out16(uint16_t port,uint16_t v) {__asm__ volatile("outw %0,%1"::"a"(v),"Nd"(port));}
static void pause400(void) {for(unsigned i=0;i<4;++i) (void)in8(ATA_ALT);}
static int ready(unsigned drq) {
    for(unsigned i=0;i<1000000;++i) {
        uint8_t s=in8(ATA_STATUS);
        if(!s || s==255) return 0;
        if(s&0x80) continue;
        if(s&0x21) return 0;
        if(!drq || (s&8)) return 1;
    }
    return 0;
}
static int idle(void) {
    for(unsigned i=0;i<1000000;++i) {uint8_t s=in8(ATA_STATUS);if(!s || s==255) return 0;if(!(s&0x88)) return 1;}
    return 0;
}
static int ata_transfer(struct ata_disk *d,uint64_t lba,unsigned count,uint8_t *out,const uint8_t *in) {
    if(!count || count>BLOCK_BULK_SECTORS || lba>=d->dev.sectors || count>d->dev.sectors-lba || (in&&!d->flushop))return 0;
    unsigned ext=lba+count>UINT64_C(0x10000000);if(ext&&!d->lba48)return 0;
    out8(0x1f6,(uint8_t)(0xe0|(d->unit<<4)|(ext?0:((lba>>24)&15))));pause400();
    if(!idle())return 0;
    if(ext){out8(0x1f2,count>>8);out8(0x1f3,lba>>24);out8(0x1f4,lba>>32);out8(0x1f5,lba>>40);}
    out8(0x1f2,count);out8(0x1f3,lba);out8(0x1f4,lba>>8);out8(0x1f5,lba>>16);
    out8(ATA_STATUS,in?(ext?0x34:0x30):(ext?0x24:0x20));pause400();
    for(unsigned n=0;n<count;++n){
        if(!ready(1))return 0;
        if(in){for(unsigned i=0;i<256;++i)out16(ATA_DATA,(uint16_t)(in[2*i]|(uint16_t)in[2*i+1]<<8));in+=512;}
        else{for(unsigned i=0;i<256;++i){uint16_t v=in16(ATA_DATA);out[i*2]=v;out[i*2+1]=v>>8;}out+=512;}
        pause400();
    }
    return ready(0)&&idle();
}
static int ata_read_many(void *arg,uint64_t lba,unsigned count,uint8_t *out){return ata_transfer(arg,lba,count,out,0);}
static int ata_write_many(void *arg,uint64_t lba,unsigned count,const uint8_t *in){return ata_transfer(arg,lba,count,0,in);}
static int ata_read(void *arg,uint64_t lba,uint8_t *out){return ata_read_many(arg,lba,1,out);}
static int ata_write(void *arg,uint64_t lba,const uint8_t *in){return ata_write_many(arg,lba,1,in);}
static int ata_flush(void *arg) {
    struct ata_disk *d=arg;if(!d->flushop)return 0;
    out8(0x1f6,(uint8_t)(0xe0|(d->unit<<4)));pause400();if(!idle())return 0;
    out8(ATA_STATUS,d->flushop);pause400();return ready(0) && idle();
}
static int identify(struct ata_disk *d,unsigned unit) {
    uint16_t w[256];d->unit=unit;
    out8(ATA_ALT,2);out8(0x1f6,0xa0|(unit<<4));pause400();
    if(!idle()) return 0;
    for(unsigned p=0x1f2;p<=0x1f5;++p) out8(p,0);
    out8(ATA_STATUS,0xec);pause400();
    if(!ready(1) || in8(0x1f4) || in8(0x1f5)) return 0;
    for(unsigned i=0;i<256;++i) w[i]=in16(ATA_DATA);
    pause400();if(!ready(0) || !idle() || !(w[49]&(1u<<9))) return 0;
    /* only 512 byte logical sectors are supported */
    if((w[106]&0xc000)==0x4000 && (w[106]&0x1000) && ((uint32_t)w[117]|((uint32_t)w[118]<<16))!=256) return 0;
    d->lba48=(w[83]&0xc400)==0x4400;
    uint64_t sectors=(uint32_t)w[60]|((uint32_t)w[61]<<16);
    if(d->lba48) {uint64_t n=0;for(unsigned i=0;i<4;++i) n|=(uint64_t)w[100+i]<<(16*i);if(n && n<=UINT64_C(0x1000000000000)) sectors=n;else d->lba48=0;}
    if(!sectors || (!d->lba48 && sectors>UINT64_C(0x10000000))) return 0;
    for(unsigned i=0;i<20;++i) {d->model[2*i]=w[27+i]>>8;d->model[2*i+1]=w[27+i];}
    d->model[40]=0;for(unsigned i=40;i && d->model[i-1]==' ';--i) d->model[i-1]=0;
    d->flushop=(w[83]&0xc000)==0x4000?(d->lba48 && (w[83]&0x2000)?0xea:(w[83]&0x1000)?0xe7:0):0;
    d->dev=(struct blockdev){sectors,ata_read,d,d->flushop?ata_write:0,d->flushop?ata_flush:0,ata_read_many,d->flushop?ata_write_many:0};return 1;
}
/* only compatibility-mode primary ide with io decoding enabled */
int ata_compat;
const struct blockdev *ata_probe(unsigned unit) {
    if(unit>=2 || !ata_compat || !identify(&disks[unit],unit)) return 0;
    struct ata_disk *d=&disks[unit];
    klog("wd%u at atabus0 drive %u: %s",unit,unit,d->model);
    klog("wd%u: %q MiB, 512 bytes/sector, %s",unit,d->dev.sectors/2048,d->lba48?"LBA48":"LBA28");
    return &d->dev;
}
