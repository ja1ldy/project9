/* SPDX-License-Identifier: ISC */
#include "user.h"
static uint64_t readle(const uint8_t *p,unsigned n) {
    uint64_t v=0;for(unsigned i=0;i<n;++i) v|=(uint64_t)p[i]<<(8*i);return v;
}
int elf_user_parse(const void *image,size_t size,struct user_image *out) {
    const uint8_t *p=image;struct user_image result={0};
    if(!p || !out || size<64 || p[0]!=127 || p[1]!='E' || p[2]!='L' || p[3]!='F' || p[4]!=2 || p[5]!=1 || p[6]!=1 || readle(p+16,2)!=2 || readle(p+18,2)!=62 || readle(p+20,4)!=1 || readle(p+52,2)!=64 || readle(p+54,2)!=56) return 0;
    uint64_t ph=readle(p+32,8),entry=readle(p+24,8);unsigned n=readle(p+56,2),pages=USER_STACK_PAGES;int executable=0;
    if(ph<64 || ph>size || !n || n>32 || n>(size-ph)/56) return 0;
    for(unsigned i=0;i<n;++i) {
        const uint8_t *h=p+ph+i*56;uint64_t type=readle(h,4);
        if(type==2 || type==3 || type==7) return 0; /* no dynamic linking, interpreter or TLS */
        if(type!=1) continue;
        uint64_t f=readle(h+4,4),off=readle(h+8,8),va=readle(h+16,8),fs=readle(h+32,8),ms=readle(h+40,8),align=readle(h+48,8);
        if(!ms || result.count==USER_SEG_MAX || (f&~7u) || !(f&4) || (f&3)==3 || fs>ms || off>size || fs>size-off || va<USER_BASE || va>=USER_BRK_BASE || ms>USER_BRK_BASE-va || (va&4095) || (off&4095) || align!=4096) return 0;
        uint64_t end=(va+ms+4095)&~UINT64_C(4095);
        for(unsigned j=0;j<result.count;++j) {
            struct user_segment *s=&result.seg[j];uint64_t other=(s->va+s->memsz+4095)&~UINT64_C(4095);
            if(va<other && s->va<end) return 0;
        }
        pages+=(unsigned)((end-va)/4096);if(pages>USER_PAGE_MAX) return 0;
        if((f&1) && entry>=va && entry-va<fs) executable=1;
        result.seg[result.count++]=(struct user_segment){va,off,fs,ms,(uint32_t)f};
    }
    if(!executable) return 0;
    result.entry=entry;*out=result;return 1;
}
