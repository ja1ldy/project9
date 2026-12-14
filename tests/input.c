/* SPDX-License-Identifier: ISC */
#include "input.h"
#include <assert.h>
#include <stdio.h>
int main(void){struct ps2_decode d={0};struct p9_input e;
    assert(ps2_decode_byte(&d,0,0x1e,&e) && e.type==P9_INPUT_KEY && e.code==0x1e && e.value==1);
    assert(ps2_decode_byte(&d,0,0x9e,&e) && !e.value);
    assert(!ps2_decode_byte(&d,0,0xe0,&e));assert(ps2_decode_byte(&d,0,0x4b,&e) && e.code==0x14b);
    assert(!ps2_decode_byte(&d,1,0,&e));assert(!ps2_decode_byte(&d,1,0x39,&e));assert(!ps2_decode_byte(&d,1,250,&e));
    assert(ps2_decode_byte(&d,1,253,&e) && e.type==P9_INPUT_POINTER && e.code==1 && e.dx==-6 && e.dy==3);
    assert(!ps2_decode_byte(&d,1,0xc8,&e));assert(!ps2_decode_byte(&d,1,1,&e));assert(!ps2_decode_byte(&d,1,2,&e));
    assert(!ps2_decode_byte(&d,0,0xe1,&e));for(int i=0;i<5;++i)assert(!ps2_decode_byte(&d,0,0x1d,&e));
    puts("input: set 1 make/break, extended key, mouse sync, signed motion and overflow PASS");return 0;
}
