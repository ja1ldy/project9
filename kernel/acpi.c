/* SPDX-License-Identifier: ISC */
#include "p9.h"
struct topology topology;
#define TABLE_MAX (192*1024)
static uint8_t root[16384], table[TABLE_MAX];
extern void power_platform(unsigned);
static int eq(const uint8_t *p,const char *s,unsigned n) {
    for(unsigned i=0;i<n;++i) if(p[i]!=(uint8_t)s[i]) return 0;
    return 1;
}
static uint32_t le32(const uint8_t *p) {return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;}
static uint64_t le64(const uint8_t *p) {return le32(p)|(uint64_t)le32(p+4)<<32;}
static uint64_t scan(uint64_t a,uint64_t end,uint8_t *r) {
    for(;a+20<=end;a+=16) {
        if(!phys_read(a,r,20) || !eq(r,"RSD PTR ",8) || !acpi_checksum(r,20)) continue;
        if(r[15]>=2) {
            if(!phys_read(a,r,36)) continue;
            uint32_t len=le32(r+20);
            if(len<36 || len>4096 || !phys_read(a,table,len) || !acpi_checksum(table,len)) continue;
        }
        return a;
    }
    return 0;
}
static size_t load(uint64_t addr,uint8_t *buf,size_t cap) {
    if(!addr || !phys_read(addr,buf,36)) return 0;
    uint32_t len=le32(buf+4);
    if(len<36 || len>cap || !phys_read(addr,buf,len) || !acpi_checksum(buf,len)) return 0;
    return len;
}
void acpi_probe(void) {
    uint8_t ebda[2], r[36]={0}; uint64_t addr=0;
    if(phys_read(0x40e,ebda,2)) {
        uint64_t base=((uint64_t)ebda[0]|(uint64_t)ebda[1]<<8)<<4;
        if(base>=0x80000 && base<=0x9fc00) addr=scan(base,base+1024,r);
    }
    if(!addr) addr=scan(0xe0000,0x100000,r);
    if(!addr) {klog("acpi0: RSDP not found");return;}
    char oem[7];for(unsigned i=0;i<6;++i) oem[i]=(char)r[9+i];oem[6]=0;
    klog("acpi0 at mainbus0: revision %u, OEM %s",(unsigned)r[15],oem);
    unsigned stride=4;size_t n=0;
    if(r[15]>=2 && le64(r+24)) {
        n=load(le64(r+24),root,sizeof(root));
        if(n && eq(root,"XSDT",4) && (n-36)%8==0) stride=8;else n=0;
    }
    if(!n) {n=load(le32(r+16),root,sizeof(root));if(!n || !eq(root,"RSDT",4) || (n-36)%4) {klog("acpi0: invalid root table");return;}}
    klog("acpi0: %s, %u table references",stride==8?"XSDT":"RSDT",(unsigned)((n-36)/stride));
    int found=0;
    for(size_t i=36;i<n;i+=stride) {
        uint64_t p=stride==8?le64(root+i):le32(root+i);
        if(!p || !phys_read(p,table,4))continue;
        if(eq(table,"FACP",4)){
            size_t len=load(p,table,sizeof(table));
            if(len>=90 && eq(r+9,"BOCHS ",6) && le32(table+64)==0x604 && table[89]==2){power_platform(1);klog("acpi0: qemu power control available");}
            struct acpi_power power;
            if(acpi_fadt(table,len,&power)) {
                if(power.pm1a && power.dsdt) {
                    size_t dsdt_len=load(power.dsdt,table,sizeof(table));
                    if(acpi_s5(table,dsdt_len,&power))
                        klog("acpi0: s5 poweroff available (pm1a 0x%x, pm1b 0x%x)",(unsigned)power.pm1a,(unsigned)power.pm1b);
                    else klog("acpi0: static s5 package unavailable");
                }
                if(power.reset)klog("acpi0: reset port 0x%x value 0x%x",(unsigned)power.reset,(unsigned)power.reset_value);
                if(power.kbc)klog("acpi0: keyboard controller reset fallback");
                power_configure(&power);
            }
            continue;
        }
        if(!eq(table,"APIC",4) || found)continue;
        size_t len=load(p,table,sizeof(table));struct madt_info m;
        if(!len || !madt_parse(table,len,&m)) {klog("acpi0: invalid MADT");continue;}
        klog("acpi0: MADT, %u processor records (%u enabled), %u I/O APICs, %u interrupt overrides",m.cpus,m.enabled,m.ioapics,m.overrides);
        klog("acpi0: local APIC address %p",m.lapic);
        if(!madt_topology(table,len,&topology)) klog("acpi0: topology rejected; using legacy interrupts");
        else if(topology.truncated) klog("acpi0: topology exceeds bootstrap capacity");
        for(size_t j=44;j<len;j+=table[j+1]) {
            const uint8_t *e=table+j;
            if(e[0]==0) klog("acpi0: processor uid %u apid %u (%s)",(unsigned)e[2],(unsigned)e[3],le32(e+4)&1?"enabled":"disabled");
            else if(e[0]==9) klog("acpi0: processor uid %u x2apid %u (%s)",le32(e+12),le32(e+4),le32(e+8)&1?"enabled":"disabled");
            else if(e[0]==1) klog("acpi0: ioapic id %u address %p gsi base %u",(unsigned)e[2],(uint64_t)le32(e+4),le32(e+8));
        }
        found=1;
    }
    if(!found) klog("acpi0: no valid MADT");
}
