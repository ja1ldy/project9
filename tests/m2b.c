/* SPDX-License-Identifier: ISC */
#include "p9.h"
#include <assert.h>
#include <stdio.h>
static void put32(uint8_t *p,uint32_t x) {for(unsigned i=0;i<4;++i) p[i]=(uint8_t)(x>>(i*8));}
static void fix(uint8_t *p,size_t n) {p[9]=0;put32(p+4,(uint32_t)n);for(size_t i=0;i<n;++i) if(i!=9) p[9]-=p[i];}
int main(void) {
    uint64_t limit=UINT64_C(1)<<40;
    assert(vm_valid_mapping(VM_BASE,0x200000,VM_WRITE,limit));
    assert(vm_valid_mapping(VM_END-4096,limit-4096,VM_EXEC,limit));
    assert(vm_valid_mapping(VM_BASE,UINT64_C(0x100000000),VM_WRITE,limit));
    assert(vm_valid_mapping(VM_BASE,0xfee00000,VM_WRITE|VM_MMIO,limit));
    assert(!vm_valid_mapping(VM_BASE,0x200000,VM_EXEC|VM_WRITE,limit));
    assert(!vm_valid_mapping(VM_BASE,0xfee00000,VM_EXEC|VM_MMIO,limit));
    assert(!vm_valid_mapping(VM_BASE,0x200000,8,limit));
    assert(!vm_valid_mapping(VM_END,0x200000,0,limit));
    assert(!vm_valid_mapping(VM_BASE-4096,0x200000,0,limit));
    assert(!vm_valid_mapping(VM_BASE+1,0x200000,0,limit));
    assert(!vm_valid_mapping(VM_BASE,0x200001,0,limit));
    assert(!vm_valid_mapping(VM_BASE,0,0,limit));
    assert(!vm_valid_mapping(VM_BASE,limit,0,limit));
    puts("vmm: high-half bounds, alignment, 64-bit addresses, MMIO and W^X policy PASS");
    uint8_t m[128]={ 'A','P','I','C' }; struct topology t;
    put32(m+36,0xfee00000);
    m[44]=0;m[45]=8;m[46]=0;m[47]=0;put32(m+48,1);
    m[52]=0;m[53]=8;m[54]=1;m[55]=1;put32(m+56,1);
    m[60]=0;m[61]=8;m[62]=2;m[63]=2;put32(m+64,0);
    m[68]=1;m[69]=12;m[70]=3;put32(m+72,0xfec00000);put32(m+76,0);
    fix(m,80);assert(madt_topology(m,80,&t));assert(t.ncpu==2&&t.nioapic==1&&t.cpu[1].id==1&&t.ioapic[0].addr==0xfec00000);
    m[55]=0;fix(m,80);assert(!madt_topology(m,80,&t));m[55]=1;
    put32(m+72,0xfec00001);fix(m,80);assert(!madt_topology(m,80,&t));put32(m+72,0xfec00000);
    m[80]=9;m[81]=16;put32(m+84,257);put32(m+88,1);put32(m+92,3);fix(m,96);
    assert(madt_topology(m,96,&t)&&t.ncpu==3&&t.cpu[2].id==257);
    m[96]=0;m[97]=8;m[99]=4;put32(m+100,1);
    m[104]=0;m[105]=8;m[107]=5;put32(m+108,1);fix(m,112);
    assert(madt_topology(m,112,&t)&&t.ncpu==4&&t.truncated);
    puts("acpi: enabled CPU records, duplicate IDs, aligned MMIO, x2APIC records and capacity PASS");
}
