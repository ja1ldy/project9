/* SPDX-License-Identifier: ISC */
#include "p9.h"
#include "storage.h"
static unsigned qemu, ich9_reset;
void power_chipset(uint32_t id) {
    switch(id){
    case 0x29168086: case 0x29178086: case 0x29188086: case 0x29198086:
    case 0x29128086: case 0x29148086:
        ich9_reset=1;break;
    default:break;
    }
}
static struct acpi_power power;
void power_platform(unsigned supported) {qemu=supported;}
int power_is_qemu(void) {return qemu!=0;}
void power_configure(const struct acpi_power *p) {power=*p;}
static uint16_t in16(uint16_t port) {
    uint16_t v;__asm__ volatile("inw %1,%0":"=a"(v):"Nd"(port));return v;
}
static void out16(uint16_t port,uint16_t v) {
    __asm__ volatile("outw %0,%1"::"a"(v),"Nd"(port));
}
static int sci_enabled(void) {
    return (in16(power.pm1a)&1)!=0;
}
static int s5(void) {
    if(!power.pm1a || !power.s5)return 0;
    if(!sci_enabled() && power.smi && power.enable) {
        out8(power.smi,power.enable);
        for(unsigned i=0;i<1000000&&!sci_enabled();++i)__asm__ volatile("pause");
    }
    if(!sci_enabled()){klog("acpi0: sci enable failed");return 0;}
    uint16_t a=(uint16_t)((in16(power.pm1a)&~0x3c00u)|(power.type_a<<10));
    uint16_t b=0;
    klog("acpi0: entering s5");
    out16(power.pm1a,a);
    if(power.pm1b){b=(uint16_t)((in16(power.pm1b)&~0x3c00u)|(power.type_b<<10));out16(power.pm1b,b);out16(power.pm1b,b|0x2000);}
    out16(power.pm1a,a|0x2000);
    delay_us(100000);return 1;
}
static int kbc_reset(void) {
    for(unsigned i=0;i<100000;++i) {
        uint8_t status=in8(0x64);
        if(status==0xff)return 0;
        if(!(status&2)){klog("reboot: keyboard controller reset");out8(0x64,0xfe);delay_us(100000);return 1;}
        __asm__ volatile("pause");
    }
    return 0;
}
int power_request(unsigned action) {
    if(rootfs.writable && !volume_flush(&rootfs.vol))return -5;
    if(action==0){klog("system halted");halt();}
    if(action==1){
        int tried=s5();
        if(qemu){out16(0x604,0x2000);return -5;}
        return tried?-5:-38;
    }
    if(action==2){
        int tried=0;
        if(power.reset){klog("reboot: acpi reset");out8(power.reset,power.reset_value);delay_us(100000);tried=1;}
        if(qemu || ich9_reset){
            klog("reboot: chipset reset control");
            uint8_t cf9=in8(0xcf9)&~0x0eu;
            out8(0xcf9,cf9|2);delay_us(50);out8(0xcf9,cf9|6);delay_us(100000);
            if(ich9_reset){out8(0xcf9,cf9|2);delay_us(50);out8(0xcf9,cf9|0x0e);delay_us(100000);}
            tried=1;
        }
        if(power.kbc && kbc_reset())tried=1;
        klog("reboot: all available reset methods returned");
        return tried?-5:-38;
    }
    return -22;
}
