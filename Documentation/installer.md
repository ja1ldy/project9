# bios boot and installation

0.13a introduces an independent project9 boot monitor based on the documented
openbsd boot(8) interface. no openbsd bootstrap implementation was copied.

The first sector still loads the fixed-position kernel entry from BIOS disk
sectors 1–1024. The entry now presents `>> Project9/amd64 BOOT [0.1]` and
`boot>` on the PC console, with a five-second default boot. Supported commands:

    boot
    boot /p9
    boot /p9.rd
    boot -s
    boot -t
    help
    reboot

`/p9` and `/p9.rd` select fixed image modes, not arbitrary UFS files. Normal
media default to `/p9`; installer media default to `/p9.rd`. `-s` requests
a single-user shell on a detected disk root; `-t` uses the VGA text console.
No `/etc/boot.conf`, arbitrary filename loading, gzip loading, or serial boot
monitor commands yet. Kernel serial logs and serial input remain supported.

## ram installer

    make TOOLPREFIX=x86_64-linux-gnu- install-media
    make TOOLPREFIX=x86_64-linux-gnu- smoke-installer
    make TOOLPREFIX=x86_64-linux-gnu- smoke-installer-usb

The 40 MiB `build/install.img` contains the ordinary 16 MiB BIOS boot region
and a 24 MiB installable disk image (16 MiB boot, 8 MiB UFS1 root). The BIOS
loader reads the latter into physical memory [4,28) MiB in 32 KiB transfers,
using a low-memory buffer and a protected-mode copy. The memory map must cover
that region with usable RAM and must not contain overlapping reserved ranges.
The region is reserved from the physical allocator and becomes a read-only
`rd0` root. Native USB storage access is not needed for this boot path.

The image starts pid 1 in a line-oriented installation menu. `S` runs the
native pksh rescue shell; `exit` returns to the menu. `I` selects an ATA/AHCI
disk and requires the literal confirmation ERASE. The installer only accepts
writable targets with at least 24 MiB and all-zero sectors 0, 1, and last.
This does not establish that the rest of the disk has no valuable data. Use
only a verified spare disk. It copies the fixed image, verifies each sector,
flushes, then writes the MBR last. There is no transactional rollback on I/O
failure; a partial write can remain. It never exposes raw sector access to
normal userspace; the install syscall is restricted to RAM installer pid 1.
The installed root is read-only, uses native pksh, and contains base utilities.
It does not yet include X11, general filesystem writes, or user/network setup.

`A` reads an explicitly embedded local `/install.conf`, exactly:

    disk=wd1
    confirm=ERASE

Build with `make install-media INSTALL_CONF=/path/to/install.conf` (plus the
appropriate TOOLPREFIX). Selecting A starts the copy without further prompts;
verify the target identity before selecting it. The response file is included
in the fixed base image but is ignored in normal boot. No DHCP, HTTP, TFTP, or
network autoinstall. `U` is an explicit unimplemented option: no disks modified.

The USB smoke test uses BIOS USB storage and a disposable virtual ATA target.
The normal smoke test uses a disposable virtual IDE installer and target. Both
compare the installed bytes against the reference image and boot the result.
`run-installer` makes a new disposable `build/installer-target.img` (refuses
an existing path); it can be removed after the VM exits.

Do not use real hardware until both smoke tests pass. The ThinkPad's native
EHCI/USB driver, real SATA controller and BIOS remain unverified. The installer
can start from a USB stick via BIOS even though the running kernel has no USB
mass storage driver. The native USB driver is needed for access after boot.
