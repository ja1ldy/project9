/* SPDX-License-Identifier: ISC */
#include "p9.h"
/* poll the legacy pc keyboard */
int keyboard_poll(void) {
    static const char normal[128] = {
        [1]=27,[2]='1',[3]='2',[4]='3',[5]='4',[6]='5',[7]='6',[8]='7',[9]='8',[10]='9',[11]='0',[12]='-',[13]='=',[14]=8,[15]=9,
        [16]='q',[17]='w',[18]='e',[19]='r',[20]='t',[21]='y',[22]='u',[23]='i',[24]='o',[25]='p',[26]='[',[27]=']',[28]=10,
        [30]='a',[31]='s',[32]='d',[33]='f',[34]='g',[35]='h',[36]='j',[37]='k',[38]='l',[39]=';',[40]=39,[41]='`',[43]=92,
        [44]='z',[45]='x',[46]='c',[47]='v',[48]='b',[49]='n',[50]='m',[51]=',',[52]='.',[53]='/',[57]=' '};
    static const char shifted[128] = {[2]='!',[3]='@',[4]='#',[5]='$',[6]='%',[7]='^',[8]='&',[9]='*',[10]='(',[11]=')',[12]='_',[13]='+',[26]='{',[27]='}',[39]=':',[40]=34,[41]='~',[43]='|',[51]='<',[52]='>',[53]='?'};
    static unsigned shift,ctrl,caps,extended;
    static unsigned queued;static int final;
    if(queued) {--queued;return queued?'[':final;}
    uint8_t st=in8(0x64);if(st==255 || !(st&1)) return -1;
    unsigned k=in8(0x60);if(st&0xe0) return -1; /* aux, parity, timeout */
    if(k==0xe0 || k==0xe1) {extended=k==0xe1?5:1;return -1;}
    if(extended) {
        unsigned was=extended--;if(was!=1 || (k&128))return -1;
        if(k==0x48)final='A';else if(k==0x50)final='B';else if(k==0x4d)final='C';else if(k==0x4b)final='D';else if(k==0x47)final='H';else if(k==0x4f)final='F';else return -1;
        queued=2;return 27;
    }
    if(k==42 || k==54) {shift|=k==42?1:2;return -1;}
    if(k==170 || k==182) {shift&=~(k==170?1u:2u);return -1;}
    if(k==29 || k==157) {ctrl=k==29;return -1;}
    if(k==58) {caps^=1;return -1;}
    if(k&128) return -1;
    int c=normal[k];if(!c) return -1;
    if(c>='a' && c<='z') {if(ctrl) return c-'a'+1;if((shift!=0)^caps) c-='a'-'A';}
    else if(shift && shifted[k]) c=shifted[k];
    return c;
}
