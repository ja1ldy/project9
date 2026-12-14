/* SPDX-License-Identifier: ISC */
#include "p9.h"
int acpi_checksum(const void *buf,size_t n) {
    const uint8_t *p=buf; uint8_t sum=0;
    while(n--) sum=(uint8_t)(sum+*p++);
    return sum==0;
}
static uint32_t le32(const uint8_t *p) {
    return (uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24;
}
static uint64_t le64(const uint8_t *p) {return le32(p)|(uint64_t)le32(p+4)<<32;}
int madt_parse(const uint8_t *p,size_t n,struct madt_info *out) {
    struct madt_info r={0};
    if(n<44 || p[0]!='A' || p[1]!='P' || p[2]!='I' || p[3]!='C' || le32(p+4)!=n || !acpi_checksum(p,n)) return 0;
    r.lapic=le32(p+36);
    for(size_t i=44;i<n;) {
        if(n-i<2 || p[i+1]<2 || p[i+1]>n-i) return 0;
        unsigned type=p[i],len=p[i+1];
        if(type==0) {if(len<8) return 0; ++r.cpus; if(le32(p+i+4)&1) ++r.enabled;}
        else if(type==1) {if(len<12) return 0; ++r.ioapics;}
        else if(type==2) {if(len<10) return 0; ++r.overrides;}
        else if(type==5) {if(len<12) return 0; r.lapic=le64(p+i+4);}
        else if(type==9) {if(len<16) return 0; ++r.cpus;if(le32(p+i+8)&1) ++r.enabled;}
        i+=len;
    }
    *out=r; return 1;
}

int madt_topology(const uint8_t *p,size_t n,struct topology *out) {
    struct madt_info info;struct topology t={0};
    if(!madt_parse(p,n,&info)) return 0;
    t.lapic=info.lapic;
    for(size_t i=44;i<n;i+=p[i+1]) {
        const uint8_t *e=p+i;uint32_t id,uid;
        if(e[0]==0 && (le32(e+4)&1)) {id=e[3];uid=e[2];}
        else if(e[0]==9 && (le32(e+8)&1)) {id=le32(e+4);uid=le32(e+12);}
        else if(e[0]==1) {
            uint64_t addr=le32(e+4);
            if(!addr || (addr&4095)) return 0;
            if(t.nioapic==P9_IOAPIC_MAX) {t.truncated=1;continue;}
            for(unsigned j=0;j<t.nioapic;++j) if(t.ioapic[j].addr==addr || t.ioapic[j].id==e[2]) return 0;
            t.ioapic[t.nioapic++]=(struct acpi_ioapic){e[2],le32(e+8),addr};continue;
        } else continue;
        for(unsigned j=0;j<t.ncpu;++j) if(t.cpu[j].id==id) return 0;
        if(t.ncpu==P9_CPU_MAX) {t.truncated=1;continue;}
        t.cpu[t.ncpu++]=(struct acpi_cpu){id,uid};
    }
    if(!t.lapic || (t.lapic&4095)) return 0;
    *out=t;return 1;
}
