# Design

Project9 keeps the xv6 process and kernel model while replacing or extending
interfaces needed for a standalone Unix-like system. It favors bounded data
structures, native binaries and editable configuration over background services.
The i386 implementation is the reference architecture; amd64 is a future port,
not a supported build target.

## Boot and memory

The BIOS boot chain uses FreeBSD BTX components and a Project9 loader. Direct
boot mounts the disk root; RAM rescue copies the partition using BIOS reads
before switching to VESA mode. Transfers fall back to smaller chunks for BIOS
compatibility. An 8 MiB bootstrap mapping leaves enough low memory for initial
page tables even at the 1984 MiB direct-map ceiling. The RAM root is reserved
before the allocator releases pages. This keeps legacy systems usable without
requiring native USB drivers at boot. The contiguous BIOS memory assumption,
32-bit addresses and direct map limit are explicit constraints, not installed
RAM measurements.

The supervisor page tables are allocated once, including framebuffer and
boot-discovered MMIO mappings. After PCI discovery, the master mapping is
sealed; process directories copy only its supervisor PDE references.
User page tables remain private. Kernel stack aliases retain their existing
guard pages and shared lifetime. New kernel MMIO ranges cannot be mapped
after sealing. Device drivers that need late mappings must first implement
a synchronized mapping and TLB invalidation design. The GM45 boot-only
[GGTT manager](graphics-memory.md) reserves and binds scanout pages before
sealing; pinned objects cannot be reclaimed during the running system.

## Storage and installation

Ext2 is the default filesystem. Project9 stores its own sector-level undo
journal outside the ext2 region; it is not an ext3/ext4 journal. The journal
must be made durable before home sectors are overwritten. Recovery rolls back
interrupted transactions and refuses unsafe journal metadata. The live root
uses 128 MiB including a 4 MiB journal. Installed roots can be larger, and the
installer offers a 2 GiB layout to avoid formatting unused disk space.
Extraction uses bounded buffering; synchronization and offline verification
remain mandatory. The bootloader is installed after verification. Archive
extraction permits only the symbolic links expected in the release sets.

## Processes and userspace

ELF32 programs link against the native runtime and a libc with imported NetBSD
components. Kernel and user ABI boundaries use explicit records. Native system
utilities, pksh, login and nvi provide the basic environment. The hostname,
login environment, startup policy and X session are configured in files under
`/etc` or the user's home directory. Current account isolation is based on
UID, primary GID and supplementary numeric groups. A restricted native `doas`
uses a kernel-mediated authenticated exec rather than setuid executables.
Real, effective and saved IDs are separate.
Descriptor tables grow on demand from eight inline slots to 64 slots,
matching the existing select ABI. File structures are allocated in reclaimable
pages with a bounded system ceiling. Process and inode records are also allocated
and reclaimed dynamically. The process table tracks the highest occupied
slot so normal scans avoid unused trailing slots.
See [stability update 1](stability-update-1.md),
[stability update 2](stability-update-2.md) and
[stability update 3](stability-update-3.md) for limits and verification.

## Display and networking

TinyX provides a local X11 display over Unix-domain sockets, with a framebuffer
shadow and CPU copy/fill paths. FVWM is the mandatory window manager for installations with X11.
Window Maker is no longer part of the release. Fontconfig uses in-memory matching caches, with FreeType/Xft for
scalable fonts. The optional NetSurf package is a lightweight browser with JavaScript disabled by
default. These choices reduce resource requirements without depending on an
external OS or compositor. Network support is an evolving native IPv4 stack;
TLS uses imported libraries, with trusted entropy required before use.

## Development constraints

Preserve the i386 baseline, existing on-disk formats and license provenance.
Prefer reproducible host regression tests plus guest and physical hardware
validation. The kernel and network stack are not fully POSIX-compliant or
security-audited. Do not infer general hardware support from one successful PC.
See the subsystem documentation for details and [benchmarks](benchmarks.md)
for observed results rather than target specifications.
