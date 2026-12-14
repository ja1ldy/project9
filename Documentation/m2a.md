# Project9/amd64 milestone 2a

## Implemented in this batch

1. Physical page allocator with normalized E820 ranges.
2. Reserve the entire first 2 MiB; reserved/disabled ranges never allocated.
3. Physical address-width limits from CPUID, 64-bit addresses above 4 GiB.
4. Bounded allocation ranges, including high-memory selection.
5. Page release with extent split/coalesce and double-free rejection.
6. Temporary supervisor-only, NX (where supported) mapping window.
7. Boot self-test writes, reads, zeroes and releases an allocated page.
8. Native 64-bit TSS and replacement GDT (same selectors as M1).
9. Guarded double-fault emergency stack (IST1).
10. Guarded NMI emergency stack (IST2).
11. Named fatal exceptions, RIP, RFLAGS and page-fault address diagnostics.
12. PIC remapping to vectors 32-47 and spurious IRQ handling.
13. Interrupt entry saves/restores all general-purpose registers and returns
    with iretq; general-register-only kernel ABI retained.
14. PIT channel 0 tick counter, bounded runtime IRQ test, then mask IRQs.
15. ACPI RSDP scan of EBDA and BIOS area, revision/checksum validation.
16. RSDT/XSDT and bounded MADT parsing, processor/x2APIC, I/O APIC and
    interrupt-override discovery. Firmware discovery is not driver attachment.
17. PCI bridge-aware enumeration, known PCI names, function/bus totals.
18. BSD-style seven-digit fractional boot timestamps, CPU feature reporting,
    and new boot-menu version. No fabricated hardware or service output.

## Limits and design choices

BSP only. No AP startup, local/I/O APIC programming, scheduler, or userland.
The fixed early allocator tracks up to 256 simultaneous page allocations and
258 free extents; this is a bootstrap allocator, not the final VM allocator.
The first 2 MiB remain reserved, including fixed bootstrap structures and the
mapping window. The window temporarily replaces the last initial identity PTE
and is single-owner; never call it from interrupts or another CPU. It does not
provide a permanent physical direct map or arbitrary process address spaces.
Above-4-GiB allocation is host-tested; high physical mappings require QEMU
with suitable memory or real hardware testing. The page self-test selects a
page above 4 GiB when available, otherwise a low physical page. The tests
never allocate firmware or reserved ranges. ACPI discovery assumes trusted BIOS
firmware; firmware table size is capped at 64 KiB and the RSDP at 4 KiB. PCI
names are a small local lookup; no storage/NIC driver is attached. Legacy PIC
and PIT are an interim implementation; APIC-based interrupts remain planned.
The emergency stacks have unmapped guard pages but deliberate fault injection
has not been performed. Existing NX/WP checks are not a full security audit.
No filesystem, installer, packages or X server are implemented in this batch.

## Validation

Host checks: `make check` compiles with -Werror, checks ELF/image layout and
emergency-stack alignment, tests E820 overlap and reservations, allocator
boundaries, exhaustion, reuse, >4 GiB, 20,000 deterministic allocation/free
operations, and MADT checksums, types and malformed lengths.

M1 was booted by the maintainer in QEMU on Debian aarch64. M2a is built and
host-tested only: QEMU was unavailable in the build environment. Run the
updated image and check the page self-test, PIT IRQ self-test and final halt.
On a 4 GiB host keep the guest at 512 MiB for the first test. Test >4 GiB
with an adequately provisioned host later. A successful firmware CPU record
for CPU1 does not mean CPU1 is online. Normal boot still halts intentionally.

## Next

APIC initialization, AP startup, permanent virtual-memory mappings, scheduler,
then ELF64 userspace and the independent ext2/VFS implementation. Preserve the
old source separately and respect licenses of future imported ports.
