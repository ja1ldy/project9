/* SPDX-License-Identifier: ISC */
#include "p9.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static void checksum(uint8_t *b,size_t n) {
    b[9]=0;unsigned sum=0;for(size_t i=0;i<n;++i)sum+=b[i];b[9]=(uint8_t)(0-sum);
}
static void pmm_tests(void) {
    struct pmm p;struct memory_range map[]={
        {0,0x400000,1,1},{0x280001,0x1000,2,1},
        {0x400000,0x800,1,1},{0x400800,0x800,1,1},
        {0x500000,0x1000,1,0},{0x100000000,0x10000,1,1}
    };
    assert(pmm_init(&p,map,6,UINT64_C(1)<<40));
    assert(p.available==0x200000-0x2000+0x1000+0x10000);
    uint64_t total=p.available,a=pmm_alloc(&p,0,UINT64_MAX),b=pmm_alloc(&p,0x100000000,UINT64_MAX);
    assert(a==0x200000 && b==0x100000000 && p.available==total-8192);
    assert(!pmm_free(&p,0x280000));assert(pmm_free(&p,a));assert(!pmm_free(&p,a));assert(pmm_free(&p,b));assert(p.available==total);
    a=pmm_alloc(&p,0x210000,0x211000);assert(a==0x210000);assert(pmm_free(&p,a));assert(p.nfree==3);
    assert(!pmm_alloc(&p,0x280000,0x282000));assert(!pmm_alloc(&p,0x500000,0x501000));
    assert(pmm_init(&p,map,6,UINT64_C(1)<<32));assert(p.available==total-0x10000);
    uint64_t slots[PMM_BOOT_ALLOCS];for(unsigned i=0;i<PMM_BOOT_ALLOCS;++i) {slots[i]=pmm_alloc(&p,0,UINT64_MAX);assert(slots[i]);}
    assert(!pmm_alloc(&p,0,UINT64_MAX));for(unsigned i=PMM_BOOT_ALLOCS;i>0;--i)assert(pmm_free(&p,slots[i-1]));assert(p.available==total-0x10000);
    map[0]=(struct memory_range){UINT64_MAX-1,3,1,1};assert(!pmm_init(&p,map,6,UINT64_C(1)<<40));
    puts("pmm: reservations, adjacent fragments, >4GiB, split/coalesce, double free, capacity, overflow PASS");
}
static void expanded_tracking(void) {
    struct pmm p;struct memory_range m={0x200000,(PMM_MAX_ALLOCS+1ULL)*PAGE_SIZE,1,1};
    static uint64_t tracking[PMM_MAX_ALLOCS];
    assert(pmm_init(&p,&m,1,UINT64_C(1)<<36));
    for(unsigned i=0;i<PMM_BOOT_ALLOCS;++i)assert(pmm_alloc(&p,0,UINT64_MAX)==m.base+i*PAGE_SIZE);
    assert(!pmm_alloc(&p,0,UINT64_MAX));
    assert(!pmm_expand(&p,0,PMM_MAX_ALLOCS));
    assert(!pmm_expand(&p,tracking,PMM_BOOT_ALLOCS));
    assert(pmm_expand(&p,tracking,PMM_MAX_ALLOCS));
    assert(!pmm_expand(&p,tracking,PMM_MAX_ALLOCS));
    for(unsigned i=PMM_BOOT_ALLOCS;i<PMM_MAX_ALLOCS;++i)assert(pmm_alloc(&p,0,UINT64_MAX)==m.base+i*PAGE_SIZE);
    assert(!pmm_alloc(&p,0,UINT64_MAX));
    assert(p.available==PAGE_SIZE);
    for(unsigned i=PMM_MAX_ALLOCS;i>0;--i)assert(pmm_free(&p,m.base+(i-1)*PAGE_SIZE));
    assert(p.available==m.length && p.nallocated==0 && p.nfree==1);
    assert(!pmm_free(&p,m.base));
    puts("pmm: tracking expansion, 32768 allocations and full release PASS");
}
static uint32_t rng=0x12345678;
static uint32_t random32(void) {rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;return rng;}
static void allocator_stress(void) {
    struct pmm p; struct memory_range m={0x200000,256*4096,1,1};
    uint8_t used[256]={0};unsigned live=0;
    assert(pmm_init(&p,&m,1,UINT64_C(1)<<36));
    for(unsigned i=0;i<20000;++i) {
        unsigned k=random32()%256;
        if(used[k]) {assert(pmm_free(&p,m.base+(uint64_t)k*4096));used[k]=0;--live;}
        else {uint64_t addr=m.base+(uint64_t)k*4096;assert(pmm_alloc(&p,addr,addr+4096)==addr);used[k]=1;++live;}
        assert(p.available==(256-live)*4096u && p.nallocated==live);
        for(size_t j=0;j<p.nfree;++j) {
            assert(p.free[j].start<p.free[j].end);
            if(j) assert(p.free[j-1].end<p.free[j].start);
        }
    }
    for(unsigned k=0;k<256;++k) if(used[k])assert(pmm_free(&p,m.base+(uint64_t)k*4096));
    assert(p.nfree==1&&p.available==m.length&&p.nallocated==0);
    puts("pmm: 20000 deterministic randomized allocate/free operations PASS");
}
static void acpi_tests(void) {
    uint8_t b[44+8+12+10+12+16]={0};memcpy(b,"APIC",4);b[4]=sizeof(b);b[38]=0xe0;b[39]=0xfe;
    unsigned i=44;b[i]=0;b[i+1]=8;b[i+4]=1;i+=8;
    b[i]=1;b[i+1]=12;i+=12;b[i]=2;b[i+1]=10;i+=10;
    b[i]=5;b[i+1]=12;b[i+8]=1;i+=12;b[i]=9;b[i+1]=16;b[i+8]=1;
    checksum(b,sizeof(b));struct madt_info r;
    assert(madt_parse(b,sizeof(b),&r));assert(r.cpus==2&&r.enabled==2&&r.ioapics==1&&r.overrides==1&&r.lapic==0x100000000);
    b[9]++;assert(!madt_parse(b,sizeof(b),&r));checksum(b,sizeof(b));
    b[45]=0;checksum(b,sizeof(b));assert(!madt_parse(b,sizeof(b),&r));
    b[45]=255;checksum(b,sizeof(b));assert(!madt_parse(b,sizeof(b),&r));
    b[45]=7;checksum(b,sizeof(b));assert(!madt_parse(b,sizeof(b),&r));
    assert(!madt_parse(b,20,&r));puts("acpi: MADT checksum, xAPIC/x2APIC, I/O APIC, override, malformed record bounds PASS");
}
static void power_tests(void) {
    uint8_t f[196]={0},d[64]={0};struct acpi_power a;
    memcpy(f,"FACP",4);f[4]=sizeof(f);f[8]=3;
    f[40]=0x20;f[41]=0x10;f[48]=0xb2;f[52]=0xa1;
    f[64]=4;f[65]=4;f[68]=8;f[69]=4;f[89]=2;f[109]=2;f[113]=4;
    f[116]=1;f[117]=8;f[119]=1;f[120]=0xf9;f[121]=0x0c;f[128]=6;
    checksum(f,sizeof(f));assert(acpi_fadt(f,sizeof(f),&a));
    assert(a.dsdt==0x1020&&a.pm1a==0x404&&a.pm1b==0x408&&a.smi==0xb2&&a.enable==0xa1&&a.reset==0xcf9&&a.reset_value==6&&a.kbc);
    f[172]=1;f[173]=16;f[175]=2;f[176]=0x14;f[177]=4;
    f[140]=0x80;f[144]=1;checksum(f,sizeof(f));assert(acpi_fadt(f,sizeof(f),&a));assert(a.pm1a==0x414&&a.dsdt==0x100000080ULL);
    f[172]=0;checksum(f,sizeof(f));assert(acpi_fadt(f,sizeof(f),&a)&&!a.pm1a);
    f[114]=0x10;checksum(f,sizeof(f));assert(acpi_fadt(f,sizeof(f),&a)&&!a.pm1a&&a.reset);
    f[116]=0;checksum(f,sizeof(f));assert(acpi_fadt(f,sizeof(f),&a)&&!a.reset);
    f[9]++;assert(!acpi_fadt(f,sizeof(f),&a));assert(!acpi_fadt(f,100,&a));
    memcpy(d,"DSDT",4);d[4]=sizeof(d);
    const uint8_t pkg[]={8,'\\','_','S','5','_',0x12,5,2,0x0a,5,1};
    memcpy(d+36,pkg,sizeof(pkg));checksum(d,sizeof(d));assert(acpi_s5(d,sizeof(d),&a)&&a.s5&&a.type_a==5&&a.type_b==1);
    d[43]=63;checksum(d,sizeof(d));assert(!acpi_s5(d,sizeof(d),&a)&&!a.s5);
    d[43]=5;d[46]=8;checksum(d,sizeof(d));assert(!acpi_s5(d,sizeof(d),&a));
    memcpy(d+36,pkg,sizeof(pkg));memcpy(d+48,pkg,sizeof(pkg));d[58]=4;checksum(d,sizeof(d));assert(!acpi_s5(d,sizeof(d),&a));
    memset(d+36,0,28);memcpy(d+36,pkg,sizeof(pkg));checksum(d,sizeof(d));d[9]++;assert(!acpi_s5(d,sizeof(d),&a));
    puts("acpi: fixed power registers reset gas static s5 package bounds and ambiguous package rejection PASS");
}
int main(void) {pmm_tests();expanded_tracking();allocator_stress();acpi_tests();power_tests();return 0;}
