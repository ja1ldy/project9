/* SPDX-License-Identifier: ISC */
#ifndef P9_INSTALL_TARGET_H
#define P9_INSTALL_TARGET_H
#include <stdint.h>
#include <string.h>
#define ROOT_START 32768ull
#define MAX_ROOT_SECTORS (2ull*1048576)
enum target_state { TARGET_BLANK, TARGET_USED, TARGET_SMALL, TARGET_RANGE,
    TARGET_READ_ERROR, TARGET_MEDIA };
static int target_zero(const uint8_t *p,unsigned n){
    for(unsigned i=0;i<n;++i)if(p[i])return 0;
    return 1;
}
static enum target_state target_probe(uint64_t sectors,
    int (*read_sector)(void *,uint64_t,uint8_t *),void *arg,int *backup_gpt){
    uint8_t b[512];int used;
    *backup_gpt=0;
    if(sectors<ROOT_START+65536)return TARGET_SMALL;
    if(sectors>INT64_MAX/512)return TARGET_RANGE;
    if(!read_sector(arg,0,b))return TARGET_READ_ERROR;
    if(!memcmp(b+440,"P9RD",4))return TARGET_MEDIA;
    used=!target_zero(b,sizeof(b));
    if(!read_sector(arg,1,b))return TARGET_READ_ERROR;
    used|=!target_zero(b,sizeof(b));
    if(!read_sector(arg,sectors-1,b))return TARGET_READ_ERROR;
    used|=!target_zero(b,sizeof(b));
    *backup_gpt=!memcmp(b,"EFI PART",8);
    return used?TARGET_USED:TARGET_BLANK;
}
static uint64_t target_root_sectors(uint64_t sectors){
    if(sectors<ROOT_START+65536||sectors>INT64_MAX/512)return 0;
    uint64_t count=sectors-ROOT_START;
    if(count>MAX_ROOT_SECTORS)count=MAX_ROOT_SECTORS;
    return count&~15ull;
}
#endif
