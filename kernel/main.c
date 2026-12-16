/* SPDX-License-Identifier: ISC */
#include "p9.h"
#include "fb.h"
#include "storage.h"
_Noreturn void halt(void) {
    for (;;) __asm__ volatile("cli; hlt");
}
unsigned cpu_phys_bits(void) {
    uint32_t r[4];cpuid(0x80000000u,0,r);
    if(r[0]>=0x80000008u) {cpuid(0x80000008u,0,r);unsigned bits=r[0]&255;if(bits>=32 && bits<=52) return bits;}
    return 36;
}
static struct pmm allocator;
/* permanent supervisor-only tracking storage, adjacent to the user workspace */
#define TRACK_VA (VM_BASE+UINT64_C(0x4400000))
#define TRACK_PAGES (PMM_MAX_ALLOCS*sizeof(uint64_t)/PAGE_SIZE)
_Static_assert(PMM_MAX_ALLOCS*sizeof(uint64_t)%PAGE_SIZE==0,"tracking alignment");
static int expand_allocator(void) {
    unsigned n=0;
    for(;n<TRACK_PAGES;++n){
        uint64_t pa=pmm_alloc(&allocator,0,UINT64_MAX);
        if(!pa)break;
        if(!vm_map(TRACK_VA+n*PAGE_SIZE,pa,VM_WRITE)){pmm_free(&allocator,pa);break;}
    }
    if(n==TRACK_PAGES && pmm_expand(&allocator,(void *)(uintptr_t)TRACK_VA,PMM_MAX_ALLOCS))return 1;
    while(n){uint64_t va=TRACK_VA+--n*PAGE_SIZE,pa;
        if(!vm_lookup(va,&pa,0)||!vm_unmap(va)||!pmm_free(&allocator,pa))halt();
    }
    return 0;
}
static void cpu_probe(void) {
    uint32_t r[4]; char vendor[13], brand[49];
    cpuid(0, 0, r);
    uint32_t words[3] = {r[1], r[3], r[2]};
    for (unsigned i = 0; i < 12; ++i) vendor[i] = (char)(words[i/4]>>(8*(i%4)));
    vendor[12] = 0;
    cpuid(0x80000000u, 0, r);
    uint32_t max = r[0];
    brand[0] = 0;
    if (max >= 0x80000004u) {
        for (unsigned i = 0; i < 3; ++i) {
            cpuid(0x80000002u+i, 0, r);
            for (unsigned j = 0; j < 16; ++j) brand[i*16+j] = (char)(r[j/4]>>(8*(j%4)));
        }
        brand[48] = 0;
    }
    cpuid(1, 0, r);
    klog("cpu0 at mainbus0 apid %u", r[1]>>24);
    unsigned edx=r[3],ecx=r[2];
    const char *name = brand;
    while (*name == ' ') ++name;
    klog("cpu0: %s, %s, id 0x%x", vendor, *name ? name : "amd64", r[0]);
    klog("cpu0: %u-bit physical addressing; APIC %s, SSE2 %s, x2APIC %s",cpu_phys_bits(),edx&(1u<<9)?"supported":"absent",edx&(1u<<26)?"supported":"absent",ecx&(1u<<21)?"supported":"absent");
}
void kernel_early(const struct boot_info *info) {
    console_init();
    idt_init();
    if(info->magic!=P9_BOOT_MAGIC || info->count>P9_MAP_MAX){
        kprintf("boot: invalid boot information\n");halt();
    }
    clock_init(info->flags);
    klog("Project9/amd64 0.14c (GENERIC)");
    klog("console: vga 80x25 text");
    klog("BIOS usable memory = %q MiB (%u map entries%s)",memory_usable(info->map,info->count)/1048576u,
        info->count,info->incomplete?", incomplete":"");
    klog("mainbus0 (root)");
    cpu_probe();
    // discover hardware while the bios text console is still active
    vm_init(info->flags,cpu_phys_bits());
    if(info->incomplete || !pmm_init(&allocator,info->map,info->count,UINT64_C(1)<<cpu_phys_bits())) {
        klog("pmm: invalid or incomplete BIOS map; refusing allocation");halt();
    }
    klog("available memory = %q MiB (%q pages)",allocator.available/1048576u,allocator.available/PAGE_SIZE);
    klog("pmm: %u free extents, physical memory below 2 MiB reserved",(unsigned)allocator.nfree);
    acpi_probe();
    pci_probe();
    klog(info->reserved[1]==1?"display: forced vga text console":"display: selecting graphics console");
}
int kernel_graphics(const struct boot_info *info) {
    idt_init();
    vm_init(info->flags,cpu_phys_bits());
    console_hold(info->reserved[0]!=0);
    fb_boot_palette(1);
    struct fb_mode fb;
    const char *display=0;
    if(info->reserved[0] && fb_parse((const uint8_t *)0x6000,&fb)){
        int safe=1;
        for(unsigned i=0;i<info->count;++i){
            const struct memory_range *r=&info->map[i];
            if(r->type==1 && r->length && r->base<fb.base+fb.bytes &&
                (r->length>UINT64_MAX-r->base || r->base+r->length>fb.base))safe=0;
        }
        if(safe)display=display_attach(info,&fb);
    }
    if(display){
        console_hold(0);
        console_replay();
        klog("fb0 at mainbus0: %s %ux%u, %u bpp, 10x20 bitmap font (%ux%u cells), pitch %u bytes",display,fb.width,fb.height,fb.depth,fb.width/10,fb.height/20,fb.pitch);
        return 0;
    }
    // restore bios text if the selected framebuffer cannot be mapped
    if(info->reserved[0])return 1;
    console_hold(0);
    console_replay();
    klog("console: vga text fallback");
    return 0;
}
void kernel_text_restored(void) {
    console_hold(0);console_init();console_replay();
    klog("console: framebuffer unusable; vga text restored");
}
void kernel_main(const struct boot_info *info) {
    unsigned bits=cpu_phys_bits();
    if(!fb_active())vm_init(info->flags,bits);
    idt_init();
    tss_init();
    idt_enable_ist();
    out8(0x70,0);
    klog("cpu0: supervisor write protection, null page and boot stack guard enabled");
    klog("cpu0: execute disable %s", info->flags&P9_BOOT_NX ? "enabled" : "not supported");
    klog("cpu0: TSS, guarded double-fault and NMI stacks configured");
    uint64_t before=allocator.available;
    uint64_t page=pmm_alloc(&allocator,UINT64_C(0x100000000),UINT64_MAX);
    if(!page) page=pmm_alloc(&allocator,0,UINT64_MAX);
    if(!page || !vm_page_test(page) || !pmm_free(&allocator,page) || allocator.available!=before) {
        klog("pmm: allocator/mapping self-test failed");halt();
    }
    klog("pmm: allocation, mapped read/write, zeroing and release passed at %p",page);
    klog("vmm: temporary physical mapping window initialized");
    page=pmm_alloc(&allocator,0,UINT64_MAX);
    if(!page || !vm_dynamic_test(page) || !pmm_free(&allocator,page)) {klog("vmm: dynamic map self-test failed");halt();}
    klog("vmm: dynamic map, protect, lookup and unmap passed (%u tables)",vm_tables_used());
    if(!expand_allocator()){klog("pmm: tracking expansion failed");halt();}
    klog("pmm: tracking expanded to %u pages",(unsigned)allocator.capacity);
    irq_init();
    klog("pic0 at mainbus0: legacy IRQ vectors 32-47");
    klog("pit0 at mainbus0: approximately 100 Hz");
    if(!timer_test()) {klog("pit0: interrupt self-test failed");halt();}
    klog("pit0: interrupt delivery passed (%q ticks)",timer_ticks());
    if(!thread_test()) {klog("sched: cooperative context test failed");halt();}
    klog("sched: two guarded kernel contexts yielded and exited (cooperative test passed)");
    unsigned online=1;
    if(lapic_init(topology.lapic)) {
        ioapic_probe();
        if(lapic_timer_test()) klog("lapic0: one-shot timer interrupt passed");
        else klog("lapic0: timer interrupt test failed");
        online=smp_start(&allocator,info->flags);
    } else klog("lapic0: unavailable; legacy PIC/PIT fallback");
    klog("cpu: %u processors online (APs idle; BSP scheduler)",online);
    klog("boot device: BIOS drive 0x%x", info->drive);
    klog("boot mode: %s", info->mode==2 ? "ramdisk installer" : info->mode ? "single user requested" : "normal");
    if(!user_workspace_init(&allocator)){klog("user: workspace allocation failed");halt();}
    if(!user_test(&allocator,info->flags)) {klog("user: ring 3 self-test failed");halt();}
    storage_probe(&allocator,info->mode,info->flags);
    console_boot_end();
    if(!user_shell(&allocator,info->flags,info->mode)) {klog("user: shell failed");halt();}
    user_workspace_free(&allocator);
    klog("kernel halted");
    halt();
}
