# amd64 architecture and migration

## Milestone 1 boot ABI

The 512-byte BIOS bootstrap loads 120 sectors from LBA 1 to physical 0x10000.
The load window is deliberately limited to 60 KiB. The first instruction of
the loaded image is 16-bit boot code; the linked image and kernel are ELF64.
The boot code collects up to 128 E820 records, checks CPU features, enables A20,
loads a GDT, switches to protected mode, creates initial page tables, enables
long mode, and calls `kernel_main` using the SysV amd64 ABI. The boot parameter
block starts at 0x5000. Its fixed 32-byte header is followed by 24-byte E820
records. An incomplete map is reported as such. The page tables occupy
0x70000..0x73fff. The initial kernel stack is 0x80000..0x83fff, with an unmapped
page below it. The initial page tables map only the first 2 MiB. M2a repurposes the last PTE as a temporary physical mapping window. These fixed
bootstrap reservations assume a normal BIOS PC conventional memory layout;
validate against E820 and EBDA before expanding hardware support.

The initial text mapping is read-only/executable; rodata is read-only and NX
if supported; writable data and stack are NX if supported. CR0.WP is set.
All mappings are supervisor-only. The bootstrap GDT descriptors have their
accessed bits pre-set before the GDT becomes read-only. The exception handler
is fatal-only. IRQs remain disabled; no TSS/IST, SMP, scheduler, user mappings,
SMEP/SMAP, stack canaries, syscall entry, randomness or user credentials exist
yet. The early stack guard cannot be relied on to print a useful diagnostic
until a separate exception stack is implemented. These are not claims of
production security.

The boot log uses observed CPU and PCI identifiers and E820 ranges. Timestamps
are elapsed since early kernel clock calibration, not a fabricated chronology.
If calibration fails, the log uses an `early` marker. The boot menu has a real
BIOS keyboard prompt supporting `boot`, `single`, and `help`. Single-user mode
is a flag for the future init process, not an existing shell.

## Migration order

1. Bootstrap (this milestone): new amd64 kernel, console, CPU/memory/PCI
   discovery, initial page protection, fatal exceptions.
2. Core kernel: higher-half virtual memory, physical allocator across >4 GiB,
   TSS/IST, interrupt controller, clock, SMP, kernel threads and scheduling.
3. Native userland: ELF64 exec, user/kernel separation, syscall ABI, VFS,
   independently implemented ext2 storage path, device nodes, TTY and init.
   Rebuild existing independently licensed ports against the new libc. Audit
   provenance before reuse; do not copy xv6-derived source. No RockFS, pledge
   or unveil. Retain credentials, strict user-pointer validation, NX/W^X,
   secure entropy, stack protection and authenticated release/package updates
   as the respective subsystems become available.
4. Services: shell-based `/etc/rc`, `/etc/rc.conf`, `/etc/rc.conf.local`,
   `/etc/rc.d/*`, and `rcctl`. Implement dependency ordering, start/stop/check,
   reverse shutdown and single-user recovery. Report only actual service results.
5. Installer: original non-curses, line-oriented program. Install/upgrade/
   autoinstall/shell entry, default answers, shell escape, network configuration,
   accounts, timezone, explicit target disk selection and destructive confirmation,
   partition/filesystem setup, signed set verification, progress, install and reboot.
   Do not advertise GPT, encryption, IPv6, sshd or other facilities until implemented.
6. Packages: separate amd64 repository and ABI identifier; rebuild packages,
   validate ELF class and machine for native binaries, use signed metadata and
   reject incompatible i386 artifacts. Proposed sets: `base.tgz`, `comp.tgz`,
   `man.tgz`, `xbase.tgz`. Use native `project9` kernel naming.
7. Graphics: import properly licensed TinyX components into a Project9-owned
   `xbase` tree, port the framebuffer/input backends to the amd64 device ABI,
   build X11 libraries and server, package as `xbase.tgz`. Retain upstream
   copyright notices. Window Maker, xterm and NetSurf can follow.
8. Release qualification: automated boot, memory and scheduler tests, storage
   crash tests, install/upgrade tests, network and desktop tests, hardware trials.

This is the original M1 design roadmap; the M2a updates are documented in [m2a.md](m2a.md). The M1 description of interrupt and TSS limitations is historical. The archive contains no copied i386 code or empty fake drivers.

M2b adds a bounded kernel mapping arena, local APIC, I/O APIC discovery,
secondary CPU startup and cooperative contexts; see [m2b.md](m2b.md).

M3a introduces an experimental single-process ELF64 ring-3 execution path;
see [m3a.md](m3a.md). This is not a complete UNIX process subsystem.

M3b adds a separately linked native C bootstrap shell and polled console input;
see [m3b.md](m3b.md).

0.6 adds VBE framebuffer console, a derived 10x20 bitmap font and a host-tested
pksh source fork. See [m4a-console.md](m4a-console.md). Native pksh is not yet
linked into the guest; the existing bootstrap shell remains in place.
