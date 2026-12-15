/* SPDX-License-Identifier: ISC */
#include "p9.h"
struct gate { uint16_t lo, selector; uint8_t ist, attr; uint16_t mid; uint32_t hi, zero; } __attribute__((packed));
struct idtr { uint16_t limit; uint64_t base; } __attribute__((packed));
static struct gate idt[256] __attribute__((aligned(16)));
extern const uintptr_t vector_table[256];
extern void syscall_entry(void);
static void install_idt(int ist) {
    for (unsigned i = 0; i < 256; ++i) {
        uintptr_t a = vector_table[i];
        idt[i] = (struct gate){ (uint16_t)a, 0x18, ist && i == 8 ? 1 : ist && i == 2 ? 2 : 0, 0x8e, (uint16_t)(a>>16), (uint32_t)(a>>32), 0 };
    }
    uintptr_t a=(uintptr_t)syscall_entry;
    idt[128]=(struct gate){(uint16_t)a,0x18,0,0xee,(uint16_t)(a>>16),(uint32_t)(a>>32),0};
    idt_load();
    out8(0x21, 0xff); out8(0xa1, 0xff);
}
void idt_load(void) {
    struct idtr reg = { sizeof(idt)-1, (uintptr_t)idt };
    __asm__ volatile("lidt %0" :: "m"(reg) : "memory");
}
void idt_init(void) {install_idt(0);}
void idt_enable_ist(void) {install_idt(1);}
_Noreturn void trap_fatal(const uint64_t *frame) {
    static const char *const names[32] = {"divide error", "debug", "NMI", "breakpoint", "overflow", "bound range", "invalid opcode", "device unavailable", "double fault", "reserved", "invalid TSS", "segment not present", "stack fault", "general protection", "page fault", "reserved", "x87 fault", "alignment check", "machine check", "SIMD fault", "virtualization", "control protection"};
    kprintf("panic: exception %q (%s) error %p rip %p rflags %p\n", frame[0], frame[0]<32 && names[frame[0]] ? names[frame[0]] : "unknown", frame[1], frame[2], frame[4]);
    if (frame[0] == 14 || frame[0] == 8) {
        uint64_t cr2; __asm__ volatile("mov %%cr2,%0" : "=r"(cr2));
        kprintf("panic: fault address %p stack %p\n", cr2, frame[5]);
    }
    halt();
}
