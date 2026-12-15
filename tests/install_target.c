/* SPDX-License-Identifier: ISC */
#include <assert.h>
#include <stdio.h>
#include "../usr/sbin/ffs/install_target.h"
struct disk {uint64_t sectors,fail;uint8_t first[512],second[512],last[512];};
static int read_sector(void *arg,uint64_t sector,uint8_t *out){
    struct disk *d=arg;
    if(sector==d->fail)return 0;
    if(sector==0)memcpy(out,d->first,512);
    else if(sector==1)memcpy(out,d->second,512);
    else if(sector==d->sectors-1)memcpy(out,d->last,512);
    else return 0;
    return 1;
}
int main(void){
    struct disk d={.sectors=625142448,.fail=UINT64_MAX};int gpt;
    assert(target_probe(d.sectors,read_sector,&d,&gpt)==TARGET_BLANK&&!gpt);
    assert(target_root_sectors(d.sectors)==2097152);
    d.first[510]=0x55;d.first[511]=0xaa;
    assert(target_probe(d.sectors,read_sector,&d,&gpt)==TARGET_USED&&!gpt);
    memcpy(d.second,"EFI PART",8);memcpy(d.last,"EFI PART",8);
    assert(target_probe(d.sectors,read_sector,&d,&gpt)==TARGET_USED&&gpt);
    memcpy(d.first+440,"P9RD",4);
    assert(target_probe(d.sectors,read_sector,&d,&gpt)==TARGET_MEDIA);
    memset(d.first,0,512);d.fail=d.sectors-1;
    assert(target_probe(d.sectors,read_sector,&d,&gpt)==TARGET_READ_ERROR);
    d.fail=UINT64_MAX;d.sectors=ROOT_START+65535;
    assert(target_probe(d.sectors,read_sector,&d,&gpt)==TARGET_SMALL);
    assert(!target_root_sectors(d.sectors));
    d.sectors=ROOT_START+65536;
    assert(target_root_sectors(d.sectors)==65536);
    d.sectors=UINT64_MAX;
    assert(target_probe(d.sectors,read_sector,&d,&gpt)==TARGET_RANGE);
    assert(!target_root_sectors(d.sectors));
    puts("install target: large disk, existing metadata, gpt, media protection and geometry checks passed");
    return 0;
}
