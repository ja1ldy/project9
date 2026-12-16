/* SPDX-License-Identifier: ISC */
#include "p9.h"
#include "input.h"
static unsigned graphics,mouse;
static unsigned shift,ctrl,caps,extended,queued;static int final;static unsigned prefix;
static struct ps2_decode decoder;
/* poll the legacy pc keyboard */
int keyboard_poll(void) {
    static const char normal[128] = {
        [1]=27,[2]='1',[3]='2',[4]='3',[5]='4',[6]='5',[7]='6',[8]='7',[9]='8',[10]='9',[11]='0',[12]='-',[13]='=',[14]=8,[15]=9,
        [16]='q',[17]='w',[18]='e',[19]='r',[20]='t',[21]='y',[22]='u',[23]='i',[24]='o',[25]='p',[26]='[',[27]=']',[28]=10,
        [30]='a',[31]='s',[32]='d',[33]='f',[34]='g',[35]='h',[36]='j',[37]='k',[38]='l',[39]=';',[40]=39,[41]='`',[43]=92,
        [44]='z',[45]='x',[46]='c',[47]='v',[48]='b',[49]='n',[50]='m',[51]=',',[52]='.',[53]='/',[57]=' '};
    static const char shifted[128] = {[2]='!',[3]='@',[4]='#',[5]='$',[6]='%',[7]='^',[8]='&',[9]='*',[10]='(',[11]=')',[12]='_',[13]='+',[26]='{',[27]='}',[39]=':',[40]=34,[41]='~',[43]='|',[51]='<',[52]='>',[53]='?'};
    if(graphics)return -1;
    if(queued) {--queued;return queued?(int)prefix:final;}
    uint8_t st=in8(0x64);if(st==255 || !(st&1)) return -1;
    unsigned k=in8(0x60);if(st&0xe0) return -1; /* aux, parity, timeout */
    if(k==0xe0 || k==0xe1) {extended=k==0xe1?5:1;return -1;}
    if(extended) {
        unsigned was=extended--;if(was!=1 || (k&128))return -1;
        if(k==0x1c||k==0x35){if(console_keypad_application()){prefix='O';final=k==0x1c?'M':'o';queued=2;return 27;}return k==0x1c?10:'/';}
        if(k==0x48)final='A';else if(k==0x50)final='B';else if(k==0x4d)final='C';else if(k==0x4b)final='D';else if(k==0x47)final='H';else if(k==0x4f)final='F';else return -1;
        prefix=(final>='A'&&final<='D'&&console_cursor_application())?'O':'[';queued=2;return 27;
    }
    if(k==42 || k==54) {shift|=k==42?1:2;return -1;}
    if(k==170 || k==182) {shift&=~(k==170?1u:2u);return -1;}
    if(k==29 || k==157) {ctrl=k==29;return -1;}
    if(k==58) {caps^=1;return -1;}
    if(k&128) return -1;
    if(k>=59&&k<=62){prefix='O';final='P'+(int)(k-59);queued=2;return 27;}
    if(k>=71&&k<=83){static const char numbers[]="789-456+1230.";static const char keys[]="wxymtuvkqrspn";
        if(console_keypad_application()){prefix='O';final=keys[k-71];queued=2;return 27;}return numbers[k-71];}
    int c=normal[k];if(!c) return -1;
    if(c>='a' && c<='z') {if(ctrl) return c-'a'+1;if((shift!=0)^caps) c-='a'-'A';}
    else if(shift && shifted[k]) c=shifted[k];
    return c;
}

/* Bounded controller access, with no IRQ ownership changes. */
static int ready(void){for(unsigned i=0;i<100000;++i){unsigned s=in8(0x64);if(s==255)return 0;if(!(s&2))return 1;}return 0;}
static int command(unsigned c){if(!ready())return 0;out8(0x64,c);return 1;}
static int aux_command(unsigned c){
    if(!command(0xd4) || !ready())return 0;
    out8(0x60,c);
    for(unsigned i=0;i<200000;++i){unsigned s=in8(0x64);if(s==255)return 0;if(s&1){unsigned b=in8(0x60);if((s&0xe0)==0x20)return b==0xfa;}}
    return 0;
}
int ps2_graphics_start(void){
    graphics=1;decoder=(struct ps2_decode){0};
    mouse=command(0xa8) && aux_command(0xf6) && aux_command(0xf4);
    if(!mouse)command(0xa7);
    return mouse;
}
void ps2_graphics_stop(void){
    if(!graphics)return;
    if(mouse){aux_command(0xf5);command(0xa7);}
    graphics=mouse=0;shift=ctrl=extended=queued=0;decoder=(struct ps2_decode){0};
}
int ps2_graphics_event(struct p9_input *e){
    if(!graphics)return 0;
    for(unsigned i=0;i<32;++i){unsigned s=in8(0x64);if(s==255 || !(s&1))return 0;
        unsigned b=in8(0x60);if(s&0xc0){decoder=(struct ps2_decode){0};continue;}
        if((s&32) && !mouse)continue;
        if(ps2_decode_byte(&decoder,!!(s&32),b,e))return 1;
    }return 0;
}
