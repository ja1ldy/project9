/* SPDX-License-Identifier: ISC */
#include "input.h"
int ps2_decode_byte(struct ps2_decode *d,unsigned aux,unsigned b,struct p9_input *e) {
    b&=255;
    if(aux){
        if(!d->count && !(b&8))return 0;
        d->packet[d->count++]=(uint8_t)b;
        if(d->count!=3)return 0;
        d->count=0;unsigned h=d->packet[0];
        if(h&0xc0)return 0;
        *e=(struct p9_input){P9_INPUT_POINTER,h&7,0,(int32_t)d->packet[1]-(h&16?256:0),-((int32_t)d->packet[2]-(h&32?256:0))};return 1;
    }
    if(d->skip){--d->skip;return 0;}
    if(b==0xe1){d->skip=5;d->extended=0;return 0;}
    if(b==0xe0){d->extended=1;return 0;}
    if(b==0xfa || b==0xfe || b==0xff || b==0){d->extended=0;return 0;}
    *e=(struct p9_input){P9_INPUT_KEY,(b&127)|(d->extended?256:0),!(b&128),0,0};d->extended=0;return 1;
}
