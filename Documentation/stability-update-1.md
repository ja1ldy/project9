# Stability update 1: resource management and legacy pksh

This is an incremental development update, not a release or a security audit.
It preserves the i386 BIOS/BTX boot path, native ABI, ext2 disk format and the
legacy pksh default. Changes were produced with substantial AI assistance and
require maintainer review, particularly of the kernel resource lifetimes.

## Descriptor allocation

Processes keep eight descriptor slots inline. The first allocation above
those slots obtains one zeroed page for up to 64 descriptors. The table
remains allocated until exit; fork allocates independent storage before
copying references, and failed fork releases that storage. The descriptor
limit rises from 32 to 64, matching the existing 64-bit `fd_set` ABI. No
syscall number or public record size changes. `RLIMIT_NOFILE` still controls
new allocations; reducing it does not invalidate existing descriptors.
Close-on-exec is a two-word bitmap and applies to all slots, including
privileged exec. Descriptor allocation failure returns ENOMEM or EMFILE on
the updated paths; global file allocation exhaustion returns ENFILE where
reported by the syscall. Some older interfaces still use generic errors.

The file structure table is now backed by pages obtained on demand and
returned to the page allocator when the final structure on a page is freed.
The existing file-table lock protects allocation, references, advisory edit
locks and page ownership. Last close copies the file structure before
returning its page, then releases its underlying resource outside the lock.
The global 256-file ceiling remains intentionally unchanged until inode
cache exhaustion and dependent socket limits can be handled safely.

PID wraparound avoids IDs still used by a live process, process group or
session. New child group/session IDs are published under the process table
lock. Waiting on INT_MIN no longer negates an unrepresentable signed value.
This does not replace the static process table or implement process quotas.

## Legacy pksh

The existing parser, evaluator, executable name, history format and startup
behavior are preserved. The editor adapts the kill-to-end-of-line (Ctrl+K)
and yank (Ctrl+Y) bindings from the supplied oksh 7.9 emacs.c reference,
using a single bounded buffer rather than importing the upstream kill ring.
Oversized history input and invalid editor buffer sizes are rejected. A yank
that would overflow the input buffer is rejected without partial insertion;
Ctrl+U clears the editor error state. This is an initial feature adaptation,
not a complete oksh fork or Vi-mode implementation. Upstream files and
notices are untouched.

## Tests

Executed successfully on the build host:

- `make -j4 check-resource check-pksh build/i386/kernel.elf build/i386/xv6.img build/i386/shell-legacy/pksh`
- `make -j4 FILESYSTEM=xv6-fs build/i386/legacy/kernel.elf`
- `make -j4 build/i386/libctest.o`
- `make -j4 check-ipv4 check-doas-policy check-native-journal check-ext2-buffer check-pksh-tilde check-boot-root`

New host coverage includes high descriptor duplication, allocation failure,
soft limit enforcement, close-on-exec flags, page reclamation, file pool
exhaustion, reused slot initialization, advisory lock conflicts and editing
buffer overflow. The native libc smoke test now includes high descriptor
select/poll, reduced resource limits, fork inheritance and close-on-exec
across exec. That guest test was compiled but not executed. The host tests
use mocked allocation and locking and do not establish SMP correctness.

No QEMU binary, e2fsprogs tooling or physical ThinkPad was available in the
inspection environment. A complete installable release and actual guest boot
were not verified. Before deployment, build on a host with the documented
prerequisites, boot a disposable disk, run the native libc test suite and
`stability`, run the shell and desktop checks, then test on supported hardware.

## Remaining work

This section describes Update 1; see [Update 2](stability-update-2.md)
for the subsequent process and inode allocator changes.

The process and inode caches remain static; inode cache exhaustion can still
panic. The 1 GiB direct-map ceiling and non-PAE memory model are unchanged.
Complete resource-limit support, signal semantics, credential separation,
doas hardening, pledge/unveil, CPU mitigations, boot arguments/logging, USB
generation tracking and SL510 investigation, RockFS, installer profiles,
network hardening and wider kernel auditing remain unimplemented in this
update. No new syscall or filesystem name is advertised for those features.
