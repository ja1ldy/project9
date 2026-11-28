<!-- Project9 contributions are under ISC. See LICENSE for scope and upstream terms. -->

# BIOS boot menu

Boot the [release image](release.md) and choose a numbered entry.

| Key | Kernel | Root |
| --- | --- | --- |
| **1** | i386 | Disk |
| **2** | i386 | Direct Live disk (writable installer media) |
| **3** | i386 | RAM rescue (source unchanged) |

The default is disk boot. Use the keyboard arrows to change the selection and Enter to boot.
Moving the selection stops the three-second countdown. Space pauses or
resumes it. Escape opens the loader prompt and R restarts the machine.

At the loader prompt, `boot`, `live` and `ram` select disk, direct Live
and RAM rescue modes respectively. `text` boots from disk and `textram`
boots with a RAM root while keeping VGA text mode. These diagnostic modes
skip VESA and Bochs framebuffer initialization; X11 is unavailable in
these modes. Loader progress is visible before graphics initialization.
In diagnostic mode, the bottom row shows `1` at kernel entry, `2` after
paging is enabled, and the current early kernel initialization stage.
Use `menu` to return, `reboot` to restart,
or `help` to list the commands.
`-display none -serial mon:stdio` presents the numbered keys and prompt
over QEMU's serial console. Both the
menu and the guest console use 9600 baud on a hardware serial connection.

The video menu prefers 640 by 480 with a banked VBE framebuffer. It falls
back to VGA graphics or a BIOS text menu. The compiled artwork in
`boot/pc/menu.vga` begins with a 768-byte VGA palette and then two
run-length encoded bitmaps. The first is a 336 by 84 title. The second
is a 252 by 84 version of the supplied `boot/pc/logo.png`. Each run
contains a count and palette index and stays within a row. The menu uses
the existing Spleen glyphs and returns to text mode before the kernel
sets up the guest display.

## Boot chain

The first sector loads the boot stage from the BIOS drive using extended
INT 13h reads. FreeBSD's `btxldr` then relocates the BTX runtime and
starts the Project9 client. The client draws the menu, reads the kernel
ELF from the same disk, loads its segments, and returns to ring zero
through BTX for the kernel handoff.

| Boot disk sectors | Purpose |
| --- | --- |
| 0 | BIOS boot sector |
| 1 through 96 | FreeBSD BTX and the Project9 loader client |
| 127 | ELF32 payload magic and size |
| 128 onward | ELF32 kernel |

The FreeBSD code is from the supplied source revision
`b5bff921452e4dcbe6c50f82ed4c7c07881d68e4`. The sources in
`boot/pc/btx` are the BIOS BTX runtime, ELF bootstrap, and client
startup and call stubs. Project9 supplies the disk layout, BIOS sector,
BTX argument declarations, menu, and kernel loader. GNU Make builds
the entire chain with the Project9 Makefile. See the
[FreeBSD BTX notice](FreeBSD-BTX-license.txt).

This boot image targets x86 BIOS with extended disk reads and VGA
or serial output. It uses fixed boot disk sectors. FreeBSD's full
loader, UEFI, and filesystem browsing are outside this port.

## Kernel diagnostics

The kernel reports its physical end and memory limit, page directory,
BIOS disk and partition geometry, framebuffer details when available,
processor discovery, APIC IDs and interrupt setup. The allocator reports
readiness after reserved RAM-root pages have been excluded. PCI enumeration
and filesystem mount messages report detected devices and root status.

## Install disk

`install.img` places the BTX loader and kernel ahead of an aligned MBR
partition containing the ext2 root. The loader reads from the BIOS
boot drive. In persistent mode the kernel locates the matching
partition on ATA, AHCI or supported USB storage. Direct Live disk boot
uses the same writable root and allows the installer. It does
not copy the filesystem or reserve its size in memory. RAM rescue copies
the partition into reserved RAM and requires an image of at most 128 MiB
and sufficient contiguous memory. Use at least 192 MiB for RAM rescue with the default image.
Direct boot is intended for lower memory use; a minimum practical RAM
configuration and USB boot timing have not yet been measured.
The kernel maps the contiguous BIOS-reported usable memory range containing
the kernel, up to a 1 GiB physical-address ceiling. RAM beyond holes or
that ceiling is not allocated.

New images have one 128 MiB root partition, including a 4 MiB
native undo journal. The same `install.img` supports all three boot choices:

```sh
make ARCH=i386
qemu-system-i386 -m 192 -smp 2 -serial mon:stdio \
  -drive file=build/i386/install.img,format=raw
```

Select 2 for direct Live boot or 3 for RAM rescue. RAM rescue replays a
pending journal in RAM, without modifying the source disk. Direct modes
replay pending transactions on the media itself. Existing larger partitions
must use a direct boot mode. Do not remove direct boot media while running.
On a non-x86 host, Make automatically probes supported cross-toolchain
prefixes including `i686-linux-gnu-`. Set `TOOLPREFIX` to override
and use QEMU TCG, not KVM.

See the [release and installation guide](release.md) for writing the
image to USB or disk and the [ext2 guide](ext2.md) for importing a previous `fs.img`.
