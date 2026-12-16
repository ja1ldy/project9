/* SPDX-License-Identifier: ISC */
#include "storage.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#define SECTORS 300u
static uint8_t disk[SECTORS*512],data[BLOCK_BULK_SECTORS*512+512],out[sizeof(data)];
static unsigned single_reads,single_writes,bulk_reads,bulk_writes,fail;
static int rd(void *arg,uint64_t lba,uint8_t *buf){(void)arg;assert(lba<SECTORS);++single_reads;memcpy(buf,disk+lba*512,512);return 1;}
static int wr(void *arg,uint64_t lba,const uint8_t *buf){(void)arg;assert(lba<SECTORS);++single_writes;memcpy(disk+lba*512,buf,512);return 1;}
static int rdm(void *arg,uint64_t lba,unsigned count,uint8_t *buf){(void)arg;assert(count<=BLOCK_BULK_SECTORS&&lba+count<=SECTORS);++bulk_reads;memcpy(buf,disk+lba*512,count*512);return 1;}
static int wrm(void *arg,uint64_t lba,unsigned count,const uint8_t *buf){(void)arg;assert(count<=BLOCK_BULK_SECTORS&&lba+count<=SECTORS);++bulk_writes;memcpy(disk+lba*512,buf,count*512);return !fail;}
int main(void){
    struct blockdev dev={SECTORS,rd,0,wr,0,rdm,wrm};struct volume vol={&dev,3,SECTORS-3};
    memset(data,0x5a,sizeof(data));assert(volume_read(&vol,0,out,512)&&out[0]==0);
    assert(volume_write(&vol,0,data,sizeof(data))&&bulk_writes==1&&single_writes==1);
    assert(volume_read(&vol,0,out,sizeof(out))&&bulk_reads==1&&!memcmp(data,out,sizeof(data)));
    assert(volume_read(&vol,0,out,512)&&out[0]==0x5a);
    unsigned reads=bulk_reads;assert(volume_read(&vol,0,out,1376));assert(volume_read(&vol,0,out,1376)&&bulk_reads==reads+1);
    assert(!memcmp(data,out,1376));
    memset(data,0x77,sizeof(data));fail=1;assert(!volume_write(&vol,0,data,1024));
    assert(volume_read(&vol,0,out,512)&&out[0]==0x77);fail=0;
    assert(volume_write(&vol,1,data,513)&&disk[3*512]==0x77&&disk[4*512+2]==0x77);
    assert(!volume_write(&vol,vol.count*512-512,data,1024));
    assert(!volume_read(&vol,vol.count*512-512,out,1024));
    dev.read_many=0;dev.write_many=0;unsigned before=single_writes;assert(volume_write(&vol,0,data,1024)&&single_writes==before+2);
    puts("block bulk: batching bounds cache invalidation failure partial sectors and fallback passed");return 0;
}
