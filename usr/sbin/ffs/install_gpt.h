/* SPDX-License-Identifier: ISC */
#ifndef P9_INSTALL_GPT_H
#define P9_INSTALL_GPT_H
#include <stdint.h>
#include <string.h>
#define GPT_KERNEL_LBA 2048ull
#define GPT_TABLE_SECTORS 32ull
static inline void gpt32(uint8_t *p,uint32_t n){for(unsigned i=0;i<4;++i)p[i]=(uint8_t)(n>>(8*i));}
static inline void gpt64(uint8_t *p,uint64_t n){for(unsigned i=0;i<8;++i)p[i]=(uint8_t)(n>>(8*i));}
static inline uint32_t gpt_crc(const uint8_t *p,size_t n){uint32_t v=~0u;while(n--){v^=*p++;for(unsigned j=0;j<8;++j)v=(v>>1)^(0xedb88320u&-(v&1u));}return ~v;}
static inline uint64_t full_root_sectors(uint64_t sectors,int gpt){
    uint64_t end=gpt?33:0;
    if(sectors>INT64_MAX/512||sectors<ROOT_START+65536+end)return 0;
    if(!gpt&&sectors>UINT64_C(0x100000000))return 0;
    return (sectors-ROOT_START-end)&~15ull;
}
static inline void gpt_header(uint8_t h[512],uint64_t sectors,uint64_t count,int backup,const uint8_t guid[16],uint32_t crc){
    memset(h,0,512);memcpy(h,"EFI PART",8);gpt32(h+8,0x10000);gpt32(h+12,92);
    gpt64(h+24,backup?sectors-1:1);gpt64(h+32,backup?1:sectors-1);
    gpt64(h+40,ROOT_START);gpt64(h+48,sectors-34);memcpy(h+56,guid,16);
    gpt64(h+72,backup?sectors-33:2);gpt32(h+80,128);gpt32(h+84,128);gpt32(h+88,crc);
    gpt32(h+16,gpt_crc(h,92));(void)count;
}
static inline void gpt_entries(uint8_t entries[16384],uint64_t count,const uint8_t guid[16]){
    // openbsd data type guid in little endian disk order
    static const uint8_t type[]={0xa0,0xc7,0x4c,0x82,0xa8,0x36,0xe3,0x11,0x89,0x0a,0x95,0x25,0x19,0xad,0x3f,0x61};
    memset(entries,0,16384);memcpy(entries,type,16);memcpy(entries+16,guid,16);
    gpt64(entries+32,ROOT_START);gpt64(entries+40,ROOT_START+count-1);
    const char *name="Project9 FFS2";for(unsigned i=0;name[i];++i)entries[56+2*i]=(uint8_t)name[i];
}
#endif
