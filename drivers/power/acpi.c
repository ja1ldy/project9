/* SPDX-License-Identifier: ISC */
#include "p9.h"
/* qemu pm1 control only when the supported virtual machine is identified */
static unsigned qemu;
void power_platform(unsigned supported) {qemu=supported;}
int power_request(unsigned action) {
    if(action==0){klog("system halted");halt();}
    if(action==1){
        if(!qemu)return -38;
        uint16_t v=0x2000,p=0x604;
        __asm__ volatile("outw %0,%1"::"a"(v),"Nd"(p));
        return -5;
    }
    if(action==2){
        if(!qemu)return -38;
        out8(0xcf9,0x06);return -5;
    }
    return -22;
}
