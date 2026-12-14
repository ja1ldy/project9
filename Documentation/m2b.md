# Project9/amd64 0.3 — milestone 2b

M2a is the runtime-verified baseline. No xv6-derived source was imported.
M2b is a development release, not a complete OS.

## Changes

1. Persistent higher-half kernel mapping arena (1 GiB virtual range).
2. Four-level page-table walking with a bounded 16-page early table pool.
3. Map, lookup, protect and unmap interfaces with local TLB invalidation.
4. Reject unaligned, out-of-range, duplicate and invalid physical mappings.
5. Reject writable/executable and executable MMIO mapping requests; NX
   enforcement still requires hardware NX, and there is no global alias audit.
6. Cache-disabled MMIO mappings, with no live cache-type changes.
7. Boot-time high-half mapping and permission-change test.
8. Retain validated enabled CPU and I/O APIC records from MADT.
9. Install all 256 interrupt vectors; dedicated APIC timer/spurious dispatch.
10. Enable xAPIC on matching hardware, retaining earlier PIC/PIT test/fallback.
11. Discover I/O APIC ID, version and pin count through actual registers.
12. Local APIC one-shot timer interrupt test.
13. Secondary CPU real/protected/long-mode trampoline and INIT/SIPI startup.
14. Per-AP GDT/TSS, guarded normal, NMI and double-fault stacks.
15. Bounded startup wait and atomic online acknowledgement; no reuse of
    mailbox or stacks after an ambiguous startup failure.
16. Native cooperative amd64 context switch and round-robin yield/exit test.
17. Host policy, topology, context switch and extended image layout tests.

## Limits and runtime gate

The local APIC is xAPIC only; I/O APIC routing is unchanged. APs (maximum
four CPUs total) enter a quiescent halt with interrupts disabled after startup;
there is no SMP scheduling, interprocessor TLB invalidation, or shared allocator
locking. All mapping and allocation APIs remain bootstrap CPU only. Page table
pages are not reclaimed; the table pool and virtual arena are intentionally
bounded. The trampoline is in low memory at 0x9000, with a mailbox at 0xa000.
The startup path uses the existing BIOS-reserved bootstrap memory convention.
The cooperative contexts are two test workers, not a process scheduler; no FPU,
preemption, syscall, user address space, disk driver, filesystem or init yet.
The old BIOS kernel transfer window remains 60 KiB. No real disk is modified.

`make check` runs host policy and allocator tests and image-layout checks.
On native amd64 hosts it also runs the context switch with actual protected
stack guard pages using the host OS; this target is skipped on arm64 hosts.
On the Raspberry Pi 5 cross-build and use `make smoke` (or manual QEMU serial
console). Expect the dynamic mapping, PIT, cooperative context, local APIC
one-shot timer, two CPUs online, and milestone 2b completion markers. QEMU was
not installed in the release build environment; guest runtime tests remain
pending. If AP initialization or APIC timer reports failure, retain the log.
The fallback path does not claim a second CPU is online without acknowledgement.
