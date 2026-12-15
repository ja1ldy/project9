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

`make install-media` builds the eight release sets and includes them in a
32 MiB rescue filesystem (FFS2 by default). The 64 MiB installer image contains
a 16 MiB BIOS boot region and a 48 MiB RAM payload. The boot monitor reads
that payload into usable memory [4,52) MiB. The RAM root is read-only.

The menu offers I (install), U (unimplemented upgrade), A (local autoinstall)
and S (native ksh rescue shell). I runs the native installer and prompts for
an ATA or AHCI disk and literal ERASE confirmation. The target must be an
unmounted spare disk of at least 48 MiB with zero first, second and last
sectors. This check is not proof that other sectors contain no valuable data.

The installer creates an inactive MBR partition at sector 32768, formats it
with native newfs -O 2 and mounts it at /mnt. It extracts base, etc, man, xbase,
xfont, xserv, xshare and kern from gzip ustar archives. After unmounting it
runs the offline checker. It then writes and verifies the fixed BIOS kernel
region and publishes the active MBR boot code last. The root is capped at
1 GiB by the current formatter. The remainder of a larger disk is unused.
Archive CRC checking detects damaged gzip streams but does not authenticate
release media. A failure can leave an inactive, partially written target.

A reads the same local response file as before:

    disk=wd1
    confirm=ERASE

The build accepts INSTALL_CONF to embed this file. U makes no changes.
There is no network setup, upgrade, user creation or interactive disklabel
editor yet. Native USB disk access after the BIOS boot is still absent.

The native installer is not runtime validated. Host tests validate the disk
format, allocator, archive extractor and BIOS image layout separately. The
new IDE and USB smoke tests are intended to validate the installed system
and offline checker against disposable images; they require QEMU and makefs.
Physical installed roots remain read-only in this development version.
