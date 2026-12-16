/* SPDX-License-Identifier: ISC */
#ifndef P9_H
#define P9_H
#include <stdint.h>
#include <stddef.h>
#define P9_BOOT_MAGIC UINT32_C(0x50394249)
#define P9_BOOT_NX 1u
#define P9_BOOT_TSC 2u
#define P9_BOOT_WRITE_ROOT 4u
#define P9_DISPLAY_AUTO 0u
#define P9_DISPLAY_TEXT 1u
#define P9_DISPLAY_NATIVE 2u
#define P9_DISPLAY_VBE 3u
static inline int p9_installed_root_write(unsigned mode){
    return mode==0;
}
#define P9_MAP_MAX 128u
struct memory_range {
    uint64_t base, length;
    uint32_t type, attributes;
};
struct boot_info {
    uint32_t magic, mode, drive, flags, count, incomplete, reserved[2];
    struct memory_range map[P9_MAP_MAX];
};
_Static_assert(offsetof(struct boot_info, map) == 32, "boot ABI");
_Static_assert(sizeof(struct memory_range) == 24, "e820 ABI");
#if defined(__x86_64__) || defined(__i386__)
static inline void out8(uint16_t p, uint8_t v) {
    __asm__ volatile("outb %0,%1" :: "a"(v), "Nd"(p));
}
static inline uint8_t in8(uint16_t p) {
    uint8_t v; __asm__ volatile("inb %1,%0" : "=a"(v) : "Nd"(p)); return v;
}
static inline void out32(uint16_t p, uint32_t v) {
    __asm__ volatile("outl %0,%1" :: "a"(v), "Nd"(p));
}
static inline uint32_t in32(uint16_t p) {
    uint32_t v; __asm__ volatile("inl %1,%0" : "=a"(v) : "Nd"(p)); return v;
}
static inline void cpuid(uint32_t leaf, uint32_t sub, uint32_t r[4]) {
    __asm__ volatile("cpuid" : "=a"(r[0]), "=b"(r[1]), "=c"(r[2]), "=d"(r[3]) : "a"(leaf), "c"(sub));
}
#endif
void console_init(void);
void console_boot_end(void);
int console_cursor_application(void);
int console_keypad_application(void);
void console_replay(void);
void console_hold(unsigned);
void kprintf(const char *, ...);
void clock_init(uint32_t);
void klog(const char *, ...);
size_t console_messages(char *, size_t);
void power_chipset(uint32_t);
void idt_init(void);
void idt_enable_ist(void);
void pci_probe(void);
uint64_t memory_usable(const struct memory_range *, size_t);
_Noreturn void halt(void);
#define PAGE_SIZE UINT64_C(4096)
#define PMM_MAX_EXTENTS (P9_MAP_MAX*2+2)
#define PMM_BOOT_ALLOCS 256u
#define PMM_MAX_ALLOCS 32768u
struct phys_extent { uint64_t start, end; };
struct pmm {
    struct phys_extent free[PMM_MAX_EXTENTS];
    uint64_t bootstrap[PMM_BOOT_ALLOCS];
    uint64_t *allocated;
    size_t capacity;
    size_t nfree, nallocated;
    uint64_t total, available;
};
int pmm_init(struct pmm *, const struct memory_range *, size_t, uint64_t);
int pmm_expand(struct pmm *, uint64_t *, size_t);
uint64_t pmm_alloc(struct pmm *, uint64_t, uint64_t);
int pmm_free(struct pmm *, uint64_t);
void vm_init(uint32_t, unsigned);
int phys_read(uint64_t, void *, size_t);
int vm_page_test(uint64_t);
void vm_guard(uintptr_t);
void tss_init(void);
void irq_init(void);
int timer_test(void);
uint64_t timer_ticks(void);
uint64_t clock_ns(void);
uint64_t rtc_epoch(void);
unsigned cpu_phys_bits(void);
void acpi_probe(void);
int acpi_checksum(const void *, size_t);
struct acpi_power {
    uint64_t dsdt;
    uint16_t pm1a, pm1b, smi, reset;
    uint8_t enable, reset_value, type_a, type_b, s5, kbc;
};
int acpi_fadt(const uint8_t *, size_t, struct acpi_power *);
int acpi_s5(const uint8_t *, size_t, struct acpi_power *);
void power_configure(const struct acpi_power *);

struct madt_info { unsigned cpus, enabled, ioapics, overrides; uint64_t lapic; };
int madt_parse(const uint8_t *, size_t, struct madt_info *);
#define VM_WRITE 1u
#define VM_EXEC 2u
#define VM_MMIO 4u
#define VM_BASE UINT64_C(0xffff800000000000)
#define VM_END (VM_BASE+UINT64_C(0x40000000))
int vm_map(uint64_t, uint64_t, unsigned);
int vm_unmap(uint64_t);
int vm_lookup(uint64_t, uint64_t *, unsigned *);
int vm_protect(uint64_t, unsigned);
unsigned vm_tables_used(void);
int vm_dynamic_test(uint64_t);
int vm_bootstrap_exec(uintptr_t);
int vm_valid_mapping(uint64_t, uint64_t, unsigned, uint64_t);
void idt_load(void);
#define P9_CPU_MAX 4u
#define P9_IOAPIC_MAX 8u
struct acpi_cpu { uint32_t id, uid; };
struct acpi_ioapic { uint32_t id, gsi; uint64_t addr; };
struct topology {
    uint64_t lapic;
    unsigned ncpu, nioapic, truncated;
    struct acpi_cpu cpu[P9_CPU_MAX];
    struct acpi_ioapic ioapic[P9_IOAPIC_MAX];
};
int madt_topology(const uint8_t *, size_t, struct topology *);
extern struct topology topology;
int lapic_init(uint64_t);
int lapic_ap_init(void);
int lapic_timer_test(void);
void lapic_irq(void);
void ioapic_probe(void);
int lapic_start(unsigned);
void delay_us(unsigned);
unsigned smp_start(struct pmm *, uint32_t);
void tss_ap_init(unsigned, uint64_t, uint64_t, uint64_t);
int thread_test(void);
void tss_set_rsp0(uint64_t);
void console_write(const char *, size_t);
int user_workspace_init(struct pmm *);
void user_workspace_free(struct pmm *);
int user_test(struct pmm *, uint32_t);
int user_shell(struct pmm *,uint32_t,uint32_t);
int console_getchar(void);
#endif
