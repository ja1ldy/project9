<!-- Project9 contributions are under ISC. See LICENSE for scope and upstream terms. -->

# Stability Update 21

AI-assisted increment based on the qualified Update 20 tree (maintainer
commit `ac7f8941`), reconstructed from the Update 20 source archive and
its console/ELF hotfix. The maintainer reported passing QEMU and SL510
regressions and published the tag `stability-update-20`.

## Supervisor mappings

The kernel previously rebuilt its direct map, fixed MMIO, framebuffer and
boot-discovered device mappings for each process address space. Build those
page tables once and copy their upper-half PDE references into each new
directory. `kvmseal` runs after PCI discovery and before `userinit`. The
master owns the tables for the lifetime of the kernel; freeing a process
clears its references and releases only its private user tables and directory.
PDEs for kernel addresses are supervisor-only, with the existing read-only
text PTEs, device cache flags, kernel stack guards and SMEP unchanged.
Hardware accessed bits may differ between directories. The existing stack
alias table remains mutable through its reserved stack allocator only;
CR3 is reloaded before entering the stack alias. No global-page or PAE
support is introduced. User mappings, including framebuffer aliases, are
private and stay below KERNBASE. User-copy checks are unchanged.

New kernel MMIO mappings are rejected after sealing; previously mapped
ranges can still be returned. All current `iomap` callers are in PCI or
ACPI discovery. A future runtime driver must not edit shared page tables
without a separate synchronization and TLB invalidation implementation.

Each process saves one 4 KiB table per populated 4 MiB supervisor region
(excluding the already-shared stack table). At 256 MiB, the direct map alone
saves 256 KiB per process; at the 1984 MiB ceiling it saves 1984 KiB per
process. Fixed MMIO and framebuffer tables save additional pages. These are
layout-derived savings, not measured runtime results.

## Process scans and memory comparisons

Process allocation and all existing `EACH_PROC` scans now stop at one past
the highest occupied slot. Allocation and release maintain this bound under
the existing process table lock, including rollback, holes and trailing slot
reclamation. Process limits, PID checks, scheduling order, priority and lock
semantics are unchanged. Kernel memory comparison checks complete 32-bit
words first and falls back to unsigned-byte ordering on a mismatch or tail.
No overread, CPU extension or change to compare semantics is required.

## Installer cache

The expanded 1021-slot installer cache is now allocated only while a target
is attached. All partial allocation failures free their pages and use the
existing 257-slot volume cache. The expanded cache is reclaimed on attach
failure and synchronized unmount. The root and data caches remain fixed.
Dirty sector ordering uses bounded in-place heapsort instead of quadratic
insertion sorting. Journal-before-home-write and flush order are unchanged.
No disk-format, syscall ABI or release-set change is introduced.

## Verification

The host-built EXT2 kernel BSS shrank from 2,118,688 to 1,582,128 bytes
(536,560 bytes saved). Both kernel variants and native `stability` linked.
Bootstrap memory checks passed. See `make check-performance`, the existing
security, storage and display regression targets, and the accompanying
technical notes. QEMU and ThinkPad runtime verification, native installation
and throughput measurement remain pending.

The native `stability perf` command reports 100 Hz elapsed ticks for 128
fork/wait and 128 fork/exec/wait cycles, 512 heap page cycles and 256 KiB
of pipe loopback, a live child's incremental allocator use, and the free
memory delta after cleanup. It does not imply a throughput improvement
until a matched before/after measurement is performed. Run in a quiet guest.
The hardening test includes an additional deliberate user read fault from
a supervisor mapping. See [testing](testing.md) and [benchmarks](benchmarks.md).
