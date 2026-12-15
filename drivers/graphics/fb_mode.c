/* SPDX-License-Identifier: ISC */
#include "fb.h"
static unsigned word(const uint8_t *p) {return p[0]|(unsigned)p[1]<<8;}
int fb_parse(const uint8_t *p, struct fb_mode *m) {
    unsigned attr=word(p), w=word(p+18), h=word(p+20), pitch=word(p+16), depth=p[25];
    uint64_t base=word(p+40)|((uint64_t)word(p+42)<<16);
    /* VBE 3.0 reports a separate linear scanline pitch and RGB layout.
     * Older firmware leaves these fields zero. */
    unsigned mask=31;
    if(word(p+50)) pitch=word(p+50);
    if(p[54] || p[56] || p[58]) mask=54;
    unsigned r=p[mask+1],g=p[mask+3],b=p[mask+5];
    if((attr&0x91)!=0x91 || p[27]!=6 || (depth!=24 && depth!=32) ||
        w<640 || w>1366 || h<400 || h>1024 || pitch<w*(depth/8) ||
        pitch>8192 || !base || base<0x200000 || (base&4095) ||
        (depth==32 && (pitch&3)) || p[mask]!=8 || p[mask+2]!=8 || p[mask+4]!=8 || r%8 || g%8 || b%8 ||
        r>=depth || g>=depth || b>=depth || r==g || r==b || g==b) return 0;
    uint64_t bytes=(uint64_t)pitch*h;
    if(bytes>8*1024*1024 || base+bytes>UINT64_C(0x100000000)) return 0;
    *m=(struct fb_mode){base,bytes,w,h,pitch,depth,r,g,b};return 1;
}
