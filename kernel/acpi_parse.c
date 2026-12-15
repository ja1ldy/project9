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

/* fixed hardware system io only */
static int io_gas(const uint8_t *p,unsigned width,uint16_t *port) {
    uint64_t a=le64(p+4);
    if(p[0]!=1 || p[1]!=width || p[2] || (p[3] && p[3]!=(width==8?1:2)) ||
       !a || a>UINT16_MAX-(width/8-1)) return 0;
    *port=(uint16_t)a;return 1;
}
static uint16_t pm_port(const uint8_t *p,size_t n,size_t legacy,size_t ext) {
    uint16_t port=0;
    if(n>=ext+12 && le64(p+ext+4)) return io_gas(p+ext,16,&port)?port:0;
    uint32_t a=le32(p+legacy);
    return a && a<UINT16_MAX?(uint16_t)a:0;
}
int acpi_fadt(const uint8_t *p,size_t n,struct acpi_power *out) {
    struct acpi_power a={0};
    if(n<116 || p[0]!='F'||p[1]!='A'||p[2]!='C'||p[3]!='P'||le32(p+4)!=n||!acpi_checksum(p,n)) return 0;
    uint32_t flags=le32(p+112),smi=le32(p+48);
    a.kbc=p[8]<3 || (p[109]&2)!=0;
    if(n>=129 && (flags&(1u<<10)) && io_gas(p+116,8,&a.reset)) a.reset_value=p[128];
    if(!(flags&(1u<<20)) && p[89]>=2) {
        a.pm1a=pm_port(p,n,64,172);a.pm1b=pm_port(p,n,68,184);
        /* do not silently omit an unsupported second control register */
        if(!a.pm1b && (le32(p+68)||(n>=196&&le64(p+188)))) a.pm1a=0;
        if(a.pm1a && a.pm1a==a.pm1b) a.pm1a=0;
        if(smi<=UINT16_MAX){a.smi=(uint16_t)smi;a.enable=p[52];}
        a.dsdt=n>=148?le64(p+140):0;
        if(!a.dsdt)a.dsdt=le32(p+40);
    }
    *out=a;return 1;
}
static int aml_int(const uint8_t **pos,const uint8_t *end,unsigned *v) {
    const uint8_t *p=*pos;unsigned n=0;uint64_t x=0;
    if(p==end)return 0;
    switch(*p++) {
    case 0:case 1:x=p[-1];break;
    case 0x0a:n=1;break;case 0x0b:n=2;break;case 0x0c:n=4;break;case 0x0e:n=8;break;
    default:return 0;
    }
    if((size_t)(end-p)<n)return 0;
    for(unsigned i=0;i<n;++i)x|=(uint64_t)p[i]<<(8*i);
    if(x>7)return 0;
    *v=(unsigned)x;*pos=p+n;return 1;
}
/* static name package subset used by legacy firmware */
int acpi_s5(const uint8_t *p,size_t n,struct acpi_power *a) {
    a->s5=0;
    if(n<36 || p[0]!='D'||p[1]!='S'||p[2]!='D'||p[3]!='T'||le32(p+4)!=n||!acpi_checksum(p,n))return 0;
    unsigned found=0,ta=0,tb=0;
    const uint8_t *end=p+n;
    for(const uint8_t *q=p+36;q<end;++q) {
        if(*q!=8)continue;
        const uint8_t *s=q+1;
        if(s<end&&*s=='\\')++s;
        if(end-s<6||s[0]!='_'||s[1]!='S'||s[2]!='5'||s[3]!='_'||s[4]!=0x12)continue;
        s+=5;
        unsigned extra=*s>>6, len=*s&(extra?15u:63u);
        if((size_t)(end-s)<extra+1 || (extra&&(*s&0x30)))continue;
        for(unsigned i=0;i<extra;++i)len|=(unsigned)s[i+1]<<(4+8*i);
        if(len<=extra+1||len>(size_t)(end-s))continue;
        const uint8_t *last=s+len;s+=extra+1;
        unsigned x,y;
        if(*s++<2||!aml_int(&s,last,&x)||!aml_int(&s,last,&y))continue;
        if(found&&(ta!=x||tb!=y))return 0;
        found=1;ta=x;tb=y;
    }
    if(!found)return 0;
    a->type_a=(uint8_t)ta;a->type_b=(uint8_t)tb;a->s5=1;return 1;
}
