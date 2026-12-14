/* SPDX-License-Identifier: ISC */
#include "storage.h"
static uint32_t crc(uint32_t v,const uint8_t *b,size_t n) {
    while(n--) {v^=*b++;for(unsigned i=0;i<8;++i)v=(v>>1)^(0xedb88320u&-(v&1u));}return v;
}
/* primary gpt only, fixed 128 byte entries, up to 128 partitions */
unsigned gpt_partitions(const struct blockdev *d,struct volume *out,unsigned cap) {
    struct volume all={d,0,d->sectors};uint8_t h[512],e[128];
    if(!volume_read(&all,512,h,512) || disk64(h)!=UINT64_C(0x5452415020494645) || disk32(h+8)!=0x10000) return 0;
    unsigned bytes=disk32(h+12);uint32_t sum=disk32(h+16);if(bytes<92 || bytes>512 || disk64(h+24)!=1 || disk64(h+32)!=d->sectors-1) return 0;
    for(unsigned i=16;i<20;++i)h[i]=0;
    if(~crc(~0u,h,bytes)!=sum) return 0;
    uint64_t first=disk64(h+40),last=disk64(h+48),table=disk64(h+72);unsigned n=disk32(h+80),size=disk32(h+84);
    if(!n || n>128 || size!=128 || first>last || last>=d->sectors-1 || table<2 || table>=first || (n+3)/4>first-table) return 0;
    uint32_t c=~0u;unsigned used=0;
    for(unsigned i=0;i<n;++i) {
        if(!volume_read(&all,table*512+i*128,e,sizeof(e)))return 0;
        c=crc(c,e,sizeof(e));unsigned nonzero=0;for(unsigned j=0;j<16;++j)nonzero|=e[j];if(!nonzero)continue;
        uint64_t a=disk64(e+32),b=disk64(e+40);if(a<first || b>last || a>b) return 0;
        if(used==cap)return 0;
        for(unsigned j=0;j<used;++j)if(a<out[j].first+out[j].count && out[j].first<=b)return 0;
        out[used++]=(struct volume){d,a,b-a+1};
    }
    return ~c==disk32(h+88)?used:0;
}
/* amd64 label at sector 1, v0 and openbsd v1, bounded to the parent slice */
unsigned bsd_partitions(const struct volume *v,struct volume *out,unsigned cap) {
    uint8_t b[148+16*52];if(!volume_read(v,512,b,148) || disk32(b)!=0x82564557 || disk32(b+132)!=0x82564557 || disk32(b+40)!=512)return 0;
    unsigned n=disk16(b+138),version=disk16(b+114);if(n<3 || n>52 || version>1 || (!version && n>16) || !volume_read(v,512,b,148+n*16))return 0;
    unsigned sum=0;for(unsigned i=0;i<148+n*16;i+=2)sum^=disk16(b+i);if(sum)return 0;
    unsigned used=0;const uint8_t *raw=b+148+2*16;
    int relative=!version && !disk32(raw+4) && v->first;
    for(unsigned i=0;i<n;++i) {
        const uint8_t *p=b+148+i*16;if(i==2 || (p[12]!=7 && p[12]!=17))continue;
        uint64_t a=disk32(p+4),len=disk32(p);
        if(version) {a|=(uint64_t)disk16(p+8)<<32;len|=(uint64_t)disk16(p+10)<<32;}
        if(relative) {if(a>=v->count)return 0;a+=v->first;}
        if(!len || a<v->first || a-v->first>=v->count || len>v->count-(a-v->first) || used==cap)return 0;
        out[used++]=(struct volume){v->dev,a,len};
    }
    return used;
}
