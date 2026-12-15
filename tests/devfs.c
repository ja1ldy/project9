/* SPDX-License-Identifier: ISC */
#include "devfs.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>
static unsigned char media[128*512];
static int rd(void *arg,uint64_t lba,uint8_t *out){(void)arg;if(lba>=128)return 0;memcpy(out,media+lba*512,512);return 1;}
int main(void) {
    assert(devfs_lookup("/dev")==DEV_DIR && devfs_lookup("/dev/null")==DEV_NULL_NODE);
    assert(devfs_lookup("/dev/zero")==DEV_ZERO_NODE && devfs_lookup("/dev/console")==DEV_CONSOLE_NODE && devfs_lookup("/dev/tty")==DEV_TTY_NODE);
    assert(devfs_lookup("/dev/null/x")==DEV_NONE && devfs_lookup("/dev/unknown")==DEV_NONE);
    uint64_t off=0;struct fsdent d;const char *names[]={".","..","null","zero","console","tty"};
    for(unsigned i=0;i<6;++i)assert(devfs_next(&off,&d)==1 && !strcmp(d.name,names[i]) && d.ino==i+1);
    assert(!devfs_next(&off,&d));off=UINT64_MAX;assert(!devfs_next(&off,&d));puts("devfs: lookup and enumeration PASS");
    struct blockdev disk={128,rd,0,0,0,0,0};struct volume v;
    media[510]=0x55;media[511]=0xaa;media[450]=0xa6;media[454]=16;media[458]=32;
    devfs_register_disk(2,&disk);
    unsigned a=devfs_lookup("/dev/sd0"),b=devfs_lookup("/dev/rsd0"),c=devfs_lookup("/dev/sd0p1");
    assert(a>=DEV_DISK_BASE && b==a+1 && c>=DEV_DISK_BASE);
    assert(devfs_volume(a,&v) && v.dev==&disk && v.first==0 && v.count==128);
    assert(devfs_volume(c,&v) && v.first==16 && v.count==32);
    assert(!devfs_lookup("/dev/sd0p2") && !devfs_lookup("/dev/sd0p0") && !devfs_lookup("/dev/sd0g129") && !devfs_lookup("/dev/sd0p1x") && !devfs_lookup("/dev/wd0"));
    off=6;const char *expected[]={"sd0","rsd0","sd0p1","rsd0p1"};
    for(unsigned i=0;i<4;++i)assert(devfs_next(&off,&d)==1 && !strcmp(d.name,expected[i]));
    assert(!devfs_next(&off,&d));
    media[458]=255;block_reset();assert(!devfs_lookup("/dev/sd0p1"));
    devfs_register_disk(2,0);assert(!devfs_lookup("/dev/sd0"));
    puts("devfs: raw and block aliases partition bounds and dynamic enumeration PASS");
}
