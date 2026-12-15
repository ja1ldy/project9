/* SPDX-License-Identifier: ISC */
#include "kmsg.h"
#include <assert.h>
#include <stdio.h>
int main(void) {
    static struct kmsg_ring r;
    static char out[P9_KMSG_SIZE];
    assert(kmsg_copy(&r,out,sizeof(out))==0);
    for(size_t i=0;i<5;++i)kmsg_append(&r,(char)('a'+i));
    assert(kmsg_copy(&r,out,3)==3 && out[0]=='c' && out[2]=='e');
    for(size_t i=0;i<P9_KMSG_SIZE+17;++i)kmsg_append(&r,(char)(i%127));
    assert(kmsg_copy(&r,out,sizeof(out))==sizeof(out));
    for(size_t i=0;i<sizeof(out);++i)assert(out[i]==(char)((i+17)%127));
    assert(kmsg_copy(&r,out,0)==0);
    puts("dmesg: empty ring, bounded snapshot, chronological wraparound PASS");
    return 0;
}
