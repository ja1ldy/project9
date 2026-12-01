# Stability update 2: process and inode allocation

This update builds on Stability Update 1. It was produced with substantial
AI assistance and requires maintainer review. The user's prior QEMU boot,
exhaustion, hardening and SMP results apply to Update 1, not to this update.

## Processes and limits

The process table now holds 128 pointers instead of 64 inline process
records. Each live or unreaped process owns a zeroed, page-aligned record
and a separate zeroed argument snapshot page. Compile-time assertions
check that both fit a physical page. The record's alignment preserves the
XSAVE alignment requirement. The kernel stack still occupies a separate
page. Failed process allocation or failed fork returns every allocated
page; successful exit retains the record until the parent reaps it.

The process table lock protects the slot array, credentials used for quota
accounting, PID assignment and process publication. Slot iteration uses a
cursor independent of the record, including across reaping and scheduler
context switches. The diagnostic console dump now takes the lock only
when available, copies a record's printable data and stack trace while
locked, and prints after unlocking. `cps` allocates a snapshot page rather
than putting the larger process listing on the kernel stack.

`getrlimit` and `setrlimit` support `RLIMIT_NPROC` (ABI value 7) in addition
to `RLIMIT_NOFILE`. The default soft and hard process limits are 64.
Nonroot fork counts all records with the caller's current UID, including
embryos, stopped processes and unreaped zombies. The caller's soft limit
controls fork, and a nonroot caller cannot raise its hard limit. Limits
are inherited across fork and retained across exec and UID changes. Root
is exempt from the per-UID limit, but not the system ceiling. Nonroot fork
is also refused once 120 total slots are occupied, leaving eight slots
available to root. The reserve is for slots, not physical memory or files;
root can still exhaust global resources. Project9 still has its existing
single UID/GID model. This is not a real/effective/saved credential split.

The process ceiling is a build-time safety bound, not preallocated process
records. The native process snapshot ABI and record size are unchanged;
newly built ps, top and vmstat use the increased ceiling. Old binaries may
only display their originally requested number of records.

## Inodes and files

Both ext2 and the optional legacy filesystem use the same page-backed inode
cache. The cache retains one shared record for each referenced device/inode
identity, counts references, clears reused records and returns empty pages
to the allocator. A build-time ceiling of 1024 active records bounds kernel
memory usage. The old `NINODE` value of 256 is retained for legacy on-disk
geometry and existing bounded directory walks; the disk format is unchanged.

An inode record is reserved before the filesystem allocates a disk inode,
so cache allocation failure does not allocate an unreferenced disk inode.
The inode lifetime sleep lock serializes allocation and final unlink/drop
with removal of the cached identity. An inode being retired cannot receive
new references. This preserves normal identity sharing during disk inode
number reuse. Existing filesystem corruption and I/O recovery limitations
are not eliminated by this change.

Checked directory lookups distinguish missing names from I/O errors and
memory exhaustion. Create, directory insertion and rename reject failed
lookups instead of treating them as absent names. Read-only path traversal
returns failure when it cannot acquire a reference; some older syscall
interfaces still report generic errors. Failure to acquire the initial root
inode remains fatal during boot. The global dynamic file structure ceiling
rises from 256 to 512; the local socket table remains 256 entries to avoid
increasing static socket memory. Per-process descriptors remain capped at
64, preserving the `select` ABI. These are bounded increases, not unlimited
resource pools or a runtime global sysctl interface.

## Tests performed in the development environment

The following completed successfully:

- `make -j6 check-resource build/i386/kernel.elf build/i386/xv6.img build/i386/libctest build/i386/bin/stability`
- `make -j6 FILESYSTEM=xv6-fs build/i386/legacy/kernel.elf build/i386/legacy/xv6-legacy.img`
- `make -j6 check-native-journal check-ext2-buffer check-ipv4 check-doas-policy check-boot-root check-pksh check-pksh-tilde`

The resource tests exercise actual allocator implementations with mocked
pages and locks: allocation failure rollback, zero initialization, UID
limits, root reserve, iteration while reclaiming records, reference identity,
file and inode ceilings, retiring inode lookup rejection, disk inode
reservation before allocation, distinguishing lookup errors from absence,
and page reclamation. They are not SMP or real disk execution tests.

## Native verification still required

Build the full system and the test image on a host with the documented
prerequisites. Boot a disposable direct-storage image in QEMU, as root:

```
stability
stability hardening
stability smp
libctest nproc
libctest inodepool
libctest
poweroff
```

The `libctest` commands require the SDK test image (`make SDK_TEST=1` or
`make build/i386/libc-install.img`). `nproc` uses a temporary child running
as UID 60000 and needs that UID to have no unrelated processes. `inodepool`
creates a temporary directory and holds 288 distinct open files across six
children, then closes and removes them. Use a disposable ext2 filesystem
with sufficient free inodes and disk space. It is not intended for the
256-inode legacy disk. The broader `libctest` checks also exercise Update 1's
high descriptors across select, poll, fork and exec.

No QEMU, e2fsprogs or physical ThinkPad was available in the development
environment. No full release or native runtime test was performed for
Update 2. Recheck native inode exhaustion, storage/journal recovery, low-RAM
boot, repeated process exhaustion, and desktop behavior before deployment.

The 1 GiB direct map, signal semantics, credential separation, doas review,
pledge/unveil, CPU mitigations, boot arguments/logging, USB hotplug and minor
reuse, RockFS, installer profiles, network security and further pksh
modernization remain outstanding. No unsupported feature is advertised.
