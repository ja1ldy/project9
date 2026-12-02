<!-- Project9 contributions are under ISC. See LICENSE for scope and upstream terms. -->

# Stability Update 20

AI-assisted increment based on Update 19 (maintainer commit `3ac3709e`).
The maintainer reported all 16 Update 19 ThinkPad checks passed, QEMU
libc, stability, hardening and SMP passed, and the branch and tag were
pushed. This increment does not change the disk format or syscall numbers.

## Execution boundary

The ELF32 loader rejects writable-executable PT_LOAD segments, limits the
program header count to 128, and retains its alignment, ordering, file
extent and user-address bounds checks. Only pages within actual load
segments are allocated; gaps between them and before the first segment
remain unmapped. This avoids allocating physical RAM merely because a
small executable has widely separated virtual addresses. Read-only text
remains protected by page permissions. Existing native linker scripts
emit separate RX and RW segments. External images with writable-executable
segments or excessive headers must be relinked.

Every CPU checks CPUID availability, maximum basic leaf and leaf 7 EBX
bit 7. After switching off the bootstrap identity map and loading the IDT,
it sets CR4.SMEP only when supported and reports the read-back status.
This blocks supervisor-mode instruction fetch from user pages on capable
hardware. Older processors execute the same i486 baseline and skip this
feature. SMEP is not NX, full W^X, SMAP, KASLR or a Spectre/Meltdown fix.
The non-PAE format cannot enforce execute-disable on user data pages.

The user alias helper rejects kernel addresses, absent/supervisor-only
PDEs, large-page PDEs and device PTEs before returning a direct-map alias.
The checked user-page path also rejects large-page PDEs. Native user
large pages are not supported.

## Process inspection

The exact `getprocs` size is a virtual high-water mark, not physical
memory; it includes the randomized stack placement. For unrelated
unprivileged callers, this field is now zero. Existing PID, identity,
state and name columns remain visible. Root retains size inspection, and
same-credential inspection follows the existing argument-access policy.
The credential comparison is shared with `getprocargv`, whose authorization
is unchanged. During privileged exec the sensitive-image flag is set before
the new stack size is published, closing the intermediate disclosure
window to the original caller's credential group. This is a scoped
information-disclosure reduction, not comprehensive process isolation.

## Core dump error handling

A short core-header write is always an incomplete dump, including the
zero-size edge case. The existing exclusive creation, mode 0600,
credential/sandbox exclusions and zero-fill behavior are unchanged.

## Qualification

`make check-kernel-hardening` extends the existing exec/resource/core
host suites with CPU feature-selection checks. `libctest execsecurity`
and the full libc suite include real native sparse ELF and protection
fixtures and a credential-separated process-size check. The host tests
cannot prove native privilege transitions or CPU execution protection.
See [testing](testing.md) for QEMU and physical qualification.

No claim of complete kernel security is made. Emergency double-fault
handling, broader kernel compiler coverage, NX/full W^X and validated
speculative-execution mitigation remain outside this increment.

## Native qualification hotfix

Init now detaches startup service descriptors from the login console.
Service output goes to the private `/var/rc.log` or is discarded with a
warning if the log is unsafe. DHCP can continue asynchronously. Password
entry stays hidden. See [firewall](firewall.md).

The native ELF test creates unique private fixtures and explicitly grants
execute permission with `fchmod`, because file creation masks mode to
0666. The fixture is removed before checking its exit status, so a failed
assertion cannot leave a fixed pathname that blocks a rerun. These changes
do not relax the executable loader or alter kernel security policy.
