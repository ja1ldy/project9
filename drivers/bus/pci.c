/* SPDX-License-Identifier: ISC */
#include "p9.h"
static uint32_t readcfg(unsigned bus,unsigned slot,unsigned fn,unsigned off) {
    out32(0xcf8,0x80000000u|(bus<<16)|(slot<<11)|(fn<<8)|(off&0xfcu));return in32(0xcfc);
}
static const char *class_name(unsigned c,unsigned s) {
    if(c==1 && s==1) return "IDE controller";
    if(c==1 && s==6) return "SATA controller";
    if(c==1 && s==8) return "NVM controller";
    if(c==2 && s==0) return "Ethernet controller";
    if(c==3) return "display controller";
    if(c==6 && s==0) return "host bridge";
    if(c==6 && s==1) return "ISA bridge";
    if(c==6 && s==4) return "PCI bridge";
    if(c==12 && s==3) return "USB controller";
    if(c==6 && s==0x80) return "other bridge";
    if(c==0x0c && s==5) return "SMBus controller";
    return "unattached device";
}
static const char *product(uint32_t id,unsigned c,unsigned s) {
    switch(id) {
    case 0x12378086: return "Intel 82441FX host bridge";
    case 0x70008086: return "Intel 82371SB PIIX3 ISA bridge";
    case 0x70108086: return "Intel 82371SB PIIX3 IDE controller";
    case 0x71138086: return "Intel 82371AB PIIX4 ACPI controller";
    case 0x100e8086: return "Intel 82540EM Gigabit Ethernet";
    case 0x2a428086: return "Intel GM45 integrated graphics";
    case 0x29178086: return "Intel ICH9M-E LPC bridge";
    case 0x29198086: return "Intel ICH9M LPC bridge";
    case 0x29228086: return "Intel ICH9 AHCI controller";
    case 0x29298086: return "Intel ICH9M AHCI controller";
    case 0x11111234: return "QEMU standard VGA";
    case 0x813910ec: return "Realtek RTL8139 Ethernet";
    default: return class_name(c,s);
    }
}
extern int ata_compat;
static uint32_t ahci_cfg;
uint64_t pci_ahci_bar(void) {
    if(!ahci_cfg)return 0;
    unsigned bus=(ahci_cfg>>16)&255,slot=(ahci_cfg>>11)&31,fn=(ahci_cfg>>8)&7;
    uint32_t bar=readcfg(bus,slot,fn,0x24);if((bar&7) || !(bar&~15u) || bar==UINT32_MAX)return 0;
    uint32_t cmd=readcfg(bus,slot,fn,4)&0xffff;
    out32(0xcf8,ahci_cfg|4);out32(0xcfc,cmd|6u);
    return bar&~15u;
}
void pci_probe(void) {
    uint8_t seen[256]={0},queue[256];unsigned next=0,end=1,devices=0;
    queue[0]=0;seen[0]=1;
    uint32_t old=in32(0xcf8);
    out32(0xcf8,0x80000000u);
    if(in32(0xcf8)!=0x80000000u) {out32(0xcf8,old);klog("pci0: configuration mechanism unavailable");return;}
    while(next<end) {
        unsigned bus=queue[next++];
        if(!bus) klog("pci0 at mainbus0 bus 0: configuration mode 1");
        else klog("pci%u: secondary bus %u",bus,bus);
        for(unsigned slot=0;slot<32;++slot) {
            if((readcfg(bus,slot,0,0)&65535u)==65535u) continue;
            unsigned count=readcfg(bus,slot,0,12)&0x00800000u?8:1;
            for(unsigned fn=0;fn<count;++fn) {
                uint32_t id=readcfg(bus,slot,fn,0);
                if((id&65535u)==65535u) continue;
                uint32_t cls=readcfg(bus,slot,fn,8);unsigned c=cls>>24,s=(cls>>16)&255;
                klog("pci%u dev %u function %u: %s (vendor 0x%x product 0x%x rev 0x%x)",bus,slot,fn,product(id,c,s),id&65535,id>>16,cls&255);
                ++devices;
                if(c==6 && s==1)power_chipset(id);
                if(c==1 && (s==1 || s==4 || s==6))
                    klog("pci%u: storage class 0x%x subclass 0x%x interface 0x%x command 0x%x bar5 0x%x",bus,c,s,(cls>>8)&255,readcfg(bus,slot,fn,4)&65535u,readcfg(bus,slot,fn,0x24));
                if(c==1 && s==6 && ((cls>>8)&255)==1 && !ahci_cfg) ahci_cfg=0x80000000u|(bus<<16)|(slot<<11)|(fn<<8);
                if(c==1 && s==1 && !(cls&0x100) && (readcfg(bus,slot,fn,4)&1)) ata_compat=1;
                if(c==6 && s==4 && ((readcfg(bus,slot,fn,12)>>16)&0x7f)==1) {
                    uint32_t buses=readcfg(bus,slot,fn,0x18);unsigned sec=(buses>>8)&255,sub=(buses>>16)&255;
                    if(sec && sec<=sub && !seen[sec]) {seen[sec]=1;queue[end++]=(uint8_t)sec;}
                }
            }
        }
    }
    out32(0xcf8,old);
    klog("pci: %u functions on %u buses (discovery only)",devices,end);
}
