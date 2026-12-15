/* SPDX-License-Identifier: ISC */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../kernel/storage.c"
static unsigned char source[P9_RD_BYTES], target[P9_RD_BYTES+512];
static unsigned writes, flushes;
static uint64_t fail_lba=UINT64_MAX;
int phys_read(uint64_t addr,void *buf,size_t n){
    if(addr<P9_RD_BASE || addr-P9_RD_BASE>sizeof(source) || n>sizeof(source)-(addr-P9_RD_BASE))return 0;
    memcpy(buf,source+(addr-P9_RD_BASE),n);return 1;
}
void block_reset(void){}
static int read_sector(void *arg,uint64_t lba,uint8_t *out){(void)arg;if(lba>=sizeof(target)/512)return 0;memcpy(out,target+lba*512,512);return 1;}
static int write_sector(void *arg,uint64_t lba,const uint8_t *in){(void)arg;if(lba==fail_lba || lba>=sizeof(target)/512)return 0;
    if(!lba)assert(writes==P9_RD_SECTORS-1 && flushes==1);
    else assert(!target[510]&&!target[511]);
    memcpy(target+lba*512,in,512);++writes;return 1;
}
static int flush(void *arg){(void)arg;++flushes;return 1;}
int main(void){
    static const struct blockdev disk={sizeof(target)/512,read_sector,0,write_sector,flush,0,0};
    dev[1]=&disk;
    source[510]=0x55;source[511]=0xaa;source[512]=123;source[sizeof(source)-1]=42;
    assert(install_control(P9_INSTALL_BEGIN,1,P9_INSTALL_CONFIRM)<0);
    ram_active=1;assert(install_control(P9_INSTALL_QUERY,1,0)==P9_RD_BYTES/1048576);
    assert(install_control(P9_INSTALL_BEGIN,1,0)<0);
    target[0]=1;assert(install_control(P9_INSTALL_BEGIN,1,P9_INSTALL_CONFIRM)<0 && writes==0);target[0]=0;
    target[512]=1;assert(install_control(P9_INSTALL_BEGIN,1,P9_INSTALL_CONFIRM)<0 && writes==0);target[512]=0;
    target[sizeof(target)-1]=1;assert(install_control(P9_INSTALL_BEGIN,1,P9_INSTALL_CONFIRM)<0 && writes==0);target[sizeof(target)-1]=0;
    assert(!install_control(P9_INSTALL_BEGIN,1,P9_INSTALL_CONFIRM));fail_lba=3;
    assert(install_control(P9_INSTALL_STEP,1,P9_INSTALL_CONFIRM)<0 && !target[510] && !target[511]);
    memset(target,0,sizeof(target));writes=flushes=0;fail_lba=UINT64_MAX;
    assert(!install_control(P9_INSTALL_BEGIN,1,P9_INSTALL_CONFIRM));long r;
    do{r=install_control(P9_INSTALL_STEP,1,P9_INSTALL_CONFIRM);}while(r>0);
    assert(r==0 && writes==P9_RD_SECTORS && flushes==2 && !memcmp(source,target,sizeof(source)));
    assert(install_control(P9_INSTALL_BEGIN,1,P9_INSTALL_CONFIRM)<0);
    puts("installer copy: mode gate, confirmation, metadata refusal, write failure, verification and MBR-last PASS");
    return 0;
}
