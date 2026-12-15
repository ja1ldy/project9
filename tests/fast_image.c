/* SPDX-License-Identifier: ISC */
#include "../usr/sbin/ffs/extract.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
static uint64_t seen;
static int consume(void *arg,uint64_t off,const uint8_t *buf,size_t n){
    (void)arg;assert(off==seen&&n==65536);for(size_t i=0;i<n;++i)if(buf[i]!=(uint8_t)((off+i)*17u+3u))return 0;seen+=n;return 1;
}
int main(int argc,char **argv){if(argc!=3)return 2;return stream_image(argv[1],strtoull(argv[2],0,10),consume,0)?0:1;}
