<!-- Project9 contributions are under ISC. See LICENSE for scope and upstream terms. -->

# Stability Update 10

AI-assisted development on Update 9, which the maintainer verified in QEMU
at 256 MiB in both boot modes with SMP and reboot. This increment introduces
three real, deliberately scoped protections. There are no on-disk changes.

## Partial ASLR

When the kernel random generator has a trusted seed, exec chooses a page
aligned gap from up to 4096 possible positions (12 bits before constraints)
between the static image and the existing guarded stack. The heap begins
above the randomized stack. The gap is not mapped and consumes no padding
pages. Fork copies present pages and skips holes in the main address range;
private mappings still require every source page to be present. Private mmap
uses a random starting page in the available file-map region, scanning
around occupied intervals and retrying from the base when necessary. A
mapping's size and collisions constrain its entropy. Extra page tables may
be allocated when mappings are dispersed. All positions fit below FB_USER.

Without trusted entropy the old deterministic placements are used; no timer
or untrusted hardware output is claimed to supply entropy. Exec still loads
fixed-address ET_EXEC images, including all existing legacy applications.
There is no PIE text randomization, kernel ASLR, NX, or full W^X. Process size
reporting is a virtual address high-water mark and may include the gap; free
memory reporting continues to measure physical pages. Existing process
inspection, disclosure bugs and inherited fork state limit security.

## Compiler canaries

Native legacy utilities, the native legacy shell and SDK C compilation
use GCC `-fstack-protector-strong` with a global guard. Some imported packages
with independent compiler flags remain outside this coverage. Both startup
assembly paths initialize the guard from the new exec entry EDX value. Old
executables ignore EDX, and a zero value retains a deterministic fallback.
The guard has a zero low byte and up to 24 random bits from the trusted
kernel generator. Unseeded execs use the fixed fallback; this permits normal
first boot on machines without an entropy device but is not strong canary
secrecy. Fork inherits the userspace guard, exec generates a new one. A
compiler check failure directly invokes exitstatus(134) without atexit
callbacks or extra sandbox authority.

Selected kernel syscall code (exec, filesystem syscalls, syscall dispatch,
process syscalls, POSIX operations, pledge, unveil, and usercopy) is compiled
with a segment-relative stack protector. A new supervisor-only, read-only
GDT data descriptor maps GS:0 to the current process's kernel guard. On trap
entry GS is loaded after saving the user's segment registers; trap return
restores them. `switchuvm` reloads the per-process descriptor before entering
or resuming its stack; the scheduler resets it to CPU-owned fallback storage
after returning from a process. The stable guard follows a blocked process
across CPU migration. The guard is seeded at process creation when possible,
or once at a fresh userspace syscall entry after trusted entropy becomes
available, before entering protected C code. It is never changed across
active protected frames. The bootstrap, scheduler, trap wrapper, and guard
initialization code itself are not instrumented. The CPU-owned fallback is
fixed. A kernel check failure is fatal and calls panic; do not deliberately
cause a kernel corruption on hardware. Double-fault handling and broader
kernel compiler coverage remain outstanding.

## Filesystem sandbox

See [unveil](unveil.md). This adds real kernel object authorization with
read and execute permissions, pins references, and denies unsupported
namespace operations. It is a subset, not full OpenBSD compatibility. The
new manual is listed in the base release manifest.

## Tests

`make check-exec-security` covers all stack gap choices and boundary cases,
private map search/collision/fallback, guard derivation and stable lifetime,
object-policy transitions and pinned reference counts, and the emitted
compiler checks for legacy shell, SDK, and kernel code. The existing
`check-sandbox` retains its default-denial check at the next unassigned
syscall number. `libctest execsecurity` samples fresh stack/mmap/guard
values across eight execs (skips entropy comparison when unseeded) and
checks the actual userspace compiler failure path in a pledged child.
`libctest unveil` tests real pathname operations, aliases and replacement,
fork/exec, and locking. The full libc suite includes both tests.

A clean build is required because kernel and userspace compiler flags and
entry ABI changed. Both filesystems' kernel and BTX builds, host tests and
link-time checks do not establish guest execution correctness, especially
for the GS transitions and sparse VM changes. Run 256 MiB, 32 MiB, 2048 MiB
and RAM rescue QEMU tests with two CPUs, plus physical SL510 qualification.
No new hardware instructions beyond the i486 compiler baseline are intended.
The reboot path is unchanged. Intel G45 remains planned after core work.
