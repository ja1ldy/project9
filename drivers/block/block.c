/* SPDX-License-Identifier: ISC */
#include "storage.h"
uint16_t disk16(const uint8_t *p) {return (uint16_t)(p[0]|p[1]<<8);}
uint32_t disk32(const uint8_t *p) {return (uint32_t)disk16(p)|((uint32_t)disk16(p+2)<<16);}
uint64_t disk64(const uint8_t *p) {return disk32(p)|((uint64_t)disk32(p+4)<<32);}
/* one sector cache, used only by the bootstrap cpu */
static uint8_t cache[512];
static const struct blockdev *cached_dev;
static uint64_t cached_lba;
void block_reset(void) {cached_dev=0;}
int volume_read(const struct volume *v,uint64_t off,void *buf,size_t n) {
    if(!v || !v->dev || !v->dev->read || v->first>v->dev->sectors || v->count>v->dev->sectors-v->first || v->count>UINT64_MAX/512) return 0;
    uint64_t bytes=v->count*512;
    if(off>bytes || n>bytes-off) return 0;
    uint8_t *dst=buf;
    while(n) {
        uint64_t lba=v->first+off/512;size_t pos=off%512,len=512-pos;
        if(len>n) len=n;
        if(cached_dev!=v->dev || cached_lba!=lba) {
            cached_dev=0;
            if(!v->dev->read(v->dev->arg,lba,cache)) return 0;
            cached_lba=lba;cached_dev=v->dev;
        }
        for(size_t i=0;i<len;++i) dst[i]=cache[pos+i];
        off+=len;dst+=len;n-=len;
    }
    return 1;
}
/* write through and invalidate on every attempted sector write */
int volume_write(const struct volume *v,uint64_t off,const void *buf,size_t n) {
    if(!v || !v->dev || !v->dev->read || !v->dev->write || v->first>v->dev->sectors || v->count>v->dev->sectors-v->first || v->count>UINT64_MAX/512) return 0;
    uint64_t bytes=v->count*512;if(off>bytes || n>bytes-off) return 0;
    const uint8_t *src=buf;uint8_t sector[512];
    while(n) {
        uint64_t lba=v->first+off/512;size_t pos=off%512,len=512-pos;
        if(len>n)len=n;
        if((pos || len<512) && !volume_read(v,off-pos,sector,512))return 0;
        for(size_t i=0;i<len;++i)sector[pos+i]=src[i];
        block_reset();if(!v->dev->write(v->dev->arg,lba,sector))return 0;
        off+=len;src+=len;n-=len;
    }
    return 1;
}
int volume_flush(const struct volume *v) {return v && v->dev && v->dev->flush && v->dev->flush(v->dev->arg);}
int mbr_volume(const struct blockdev *d,unsigned index,struct volume *v,unsigned *type) {
    uint8_t m[512];struct volume all={d,0,d->sectors};
    if(index>=4 || !volume_read(&all,0,m,sizeof(m)) || disk16(m+510)!=0xaa55) return 0;
    const uint8_t *p=m+446+16*index;
    uint64_t first=disk32(p+8),count=disk32(p+12);
    if((p[0]!=0 && p[0]!=0x80) || !p[4] || !first || !count || first>=d->sectors || count>d->sectors-first) return 0;
    *v=(struct volume){d,first,count};*type=p[4];return 1;
}
