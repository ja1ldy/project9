<!-- Project9 contributions are under ISC. See LICENSE for scope and upstream terms. -->

# Stability Update 9

This AI-assisted increment starts from Update 8, for which the maintainer
reported all 12 ThinkPad SL510 qualification checks passing, including
repeated reboot cycles and filesystem persistence. The restart implementation
is unchanged. Intel G45 graphics support is a later, separate project phase.

## Process kernel stack guard pages

Each process still allocates one 4096-byte physical kernel stack. A single
page-aligned, zero-initialized page table in the kernel image maps the stack
pages in a reserved virtual window starting at 0xfc000000. The page for slot
n is at 0xfc000000 + (2*n+1)*4096. The immediately preceding and following
pages are not present. Neither the shared directory entry nor the stack
entries has the user-accessible bit. No guard pages consume physical RAM.
The existing direct physical map remains in place.

The table is attached to every complete kernel/process page directory and
detached before freeing a directory, including failed exec and fork cleanup.
It is never freed with a process address space. The reserved process slot
owns the mapping until stack teardown; the slot is not released until the
backing page is reclaimed. Allocation failure leaves the slot unmapped.

The scheduler reloads CR3 before using a process's stack alias. Exec retains
that same alias across address-space replacement. Fork and initial process
setup write the new trapframe and saved context through the backing page,
not a foreign virtual stack alias. Sleeping-process diagnostic unwinding
also uses the direct mapping, checks alignment and bounds, and limits the
frame chain. The scheduler and other CPUs must not dereference foreign
stack aliases; newly added foreign-stack inspection must use kstackptr under
appropriate lifetime protection. No TLB shootdown for foreign aliases is
implemented. The scheduler checks the mapping and both adjacent guard entries
on each switch to a process address space. Do not use stack aliases with
V2P for DMA; the existing device DMA allocations use the direct map.

The stack window consumes one 4 MiB directory region, reducing the dynamic
MMIO mapping window before the existing framebuffer from 16 to 12 MiB. The
physical direct-map ceiling stays at 1984 MiB, and the framebuffer mapping
and current PCI hardware probing are unchanged. Generic mappages rejects
requests overlapping the reserved window. The static shared table adds 4 KiB
of kernel storage, plus the small amount of code and any linker alignment.
There is no additional physical page allocation per process.

## Limits

These are real unmapped guards for process kernel stacks, not compiler
canaries. CPU startup and scheduler stacks remain on the physical direct
map. An overflow crossing the guard can fault during stack exception entry;
without a dedicated double-fault stack, the machine may halt or triple-fault
and reset. A large stack-pointer jump can skip a single guard page. No
recoverable overflow, general kernel memory safety, NX, ASLR, or canary
implementation is claimed. There is no new syscall or on-disk format.
Unveil and DNS-only pledge are still not implemented. The existing resolver
work alone does not provide a secure object authorization boundary.

## Verification

Host check-kstack exercises the actual shared table functions: all 128 slots,
adjacent unmapped entries, supervisor permissions, checked direct-map alias
bounds, allocation failure, release/reuse, and shared-table detach semantics
(including hardware accessed/dirty flags). The linked-kernel memory budget
test also verifies that the table is one aligned page of writable BSS.
Both i386 kernel/BTX configurations compiled and passed the linked memory
budget checks: ext2 has 1219 bootstrap pages free and legacy has 1213; 508
are required for maximum mappings. Host regression targets check-sandbox,
check-resource, check-reboot, check-boot-root, check-doas-policy, check-ipv4,
check-usb-storage, check-random, check-native-journal, check-ext2-buffer,
check-pksh, check-pksh-tilde, check-re and check-fb-render passed as well.
These tests do not execute CPU context switching or hardware page faults.
QEMU, e2fsprogs and the SL510 were unavailable in the development container.

## Guest qualification

Build the SDK image and use disk boot in QEMU at 256 MiB, then at 32 MiB and
2048 MiB. Confirm the boot diagnostic "mem: process kernel stacks have
unmapped guard pages", run the full libctest, inodepool, stability, stability
hardening and SMP tests, and exercise repeated fork, exec and reaping. Verify
reboot and poweroff separately. Repeat 256 MiB RAM rescue. Only after these
checks pass, flash spare USB media for the SL510 and repeat the checks,
including graphics, storage and hotplug. Preserve Update 8 recovery media.
Do not deliberately trigger a kernel overflow on physical hardware.
