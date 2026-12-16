/* SPDX-License-Identifier: ISC */
#include <assert.h>
#include <stdio.h>
#include "storage.h"
#define ROOT_START 32768ull
#include "../usr/sbin/ffs/install_gpt.h"
static uint8_t header[512],entries[16384];
static int read_sector(void *arg,uint64_t lba,uint8_t *out){
    (void)arg;if(lba==1)memcpy(out,header,512);
    else if(lba>=2&&lba<34)memcpy(out,entries+(lba-2)*512,512);
    else return 0;
    return 1;
}
int main(void){
    uint64_t small=625142448,large=3ull<<31;
    assert(full_root_sectors(small,0)==((small-ROOT_START)&~15ull));
    assert(full_root_sectors(1ull<<32,0)>0&&!full_root_sectors((1ull<<32)+1,0));
    assert(!full_root_sectors(UINT64_MAX,1));
    uint64_t count=full_root_sectors(large,1);uint8_t guid[16]={1},backup[512];
    assert(count&&ROOT_START+count<=large-33);
    gpt_entries(entries,count,guid);uint32_t crc=gpt_crc(entries,sizeof(entries));
    gpt_header(header,large,count,0,guid,crc);gpt_header(backup,large,count,1,guid,crc);
    assert(disk64(backup+24)==large-1&&disk64(backup+72)==large-33);
    uint32_t sum=disk32(backup+16);gpt32(backup+16,0);assert(sum==gpt_crc(backup,92));
    struct blockdev d={.sectors=large,.read=read_sector};struct volume v[1];
    assert(gpt_partitions(&d,v,1)==1&&v[0].first==ROOT_START&&v[0].count==count);
    entries[70]^=1;block_reset();assert(!gpt_partitions(&d,v,1));
    puts("full install: mbr boundary gpt geometry primary parser backup crc and corruption rejection PASS");
}
