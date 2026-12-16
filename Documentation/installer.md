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
    boot -g
    boot -v
    boot -w
    help
    reboot

`/p9` and `/p9.rd` select fixed image modes, not arbitrary UFS files. Normal
media default to `/p9`; installer media default to `/p9.rd`. `-s` requests
a single-user shell on a detected disk root; `-t` uses the VGA text console.
GM45 is probed automatically with VBE fallback. `-g` is retained as an alias.
`-v` forces the firmware framebuffer. normal boot enables experimental writes on marked installed FFS2 roots
after the clean allocation audit. `-w` remains a compatibility alias. `-s`
forces a read-only root.
No `/etc/boot.conf`, arbitrary filename loading, gzip loading, or serial boot
monitor commands yet. Kernel serial logs and serial input remain supported.

## ram installer

`make install-media` stages a complete installed tree and builds an FFS2
image on the host. the image is checked with host fsck_ffs and compressed
into the 32 MiB rescue filesystem. the eight distribution sets remain
available through `make release-sets` for separate packaging. The 64 MiB installer image contains
a 16 MiB BIOS boot region and a 48 MiB RAM payload. The boot monitor reads
that payload into usable memory [4,52) MiB. The RAM root is read-only.

The menu offers I (install), U (unimplemented upgrade), A (local autoinstall)
and S (native ksh rescue shell). I runs the native installer and prompts for
an ATA or AHCI disk and literal ERASE confirmation. The target must be an
unmounted writable whole spare disk of at least 48 MiB with 512 byte logical
sectors. Nonzero first, second or last sectors require an additional interactive
confirmation such as `ERASE sd0`. Autoinstall still requires zero metadata
sectors. The P9RD installer media marker is always refused. These checks do
not prove that other sectors contain no valuable data. Reinstallation replaces
the partition table and invalidates old GPT headers; it does not securely erase
all existing data.

The installer creates an inactive MBR partition at sector 32768 and streams
the prebuilt FFS2 image in 64 KiB chunks. It flushes the disk and compares
every byte against a second decompression pass. It then writes and verifies
the fixed BIOS kernel window and publishes the active MBR boot code last.
No per-file allocation, target-side formatting or archive extraction is
needed. The host offline checker must succeed before the image is packaged.
The gzip stream must have the exact declared length and a valid CRC with no
trailing data. This detects accidental corruption but is not authentication.
A failure can leave an inactive, partially written target.

The default root size is 64 MiB and requires an 80 MiB target. Set
`INSTALL_ROOT_MIB=1024` for a 1 GiB root on a large HDD, or choose a value
between 32 and 1024 MiB. The host formatter and checker must accept the
chosen geometry. Unused disk space is not partitioned by this version.
AHCI and ATA use up to 128 sectors per command for aligned transfers;
AHCI retains single-sector operation if bulk DMA buffers cannot be reserved.

A reads the same local response file as before:

    disk=wd1
    confirm=ERASE

The build accepts INSTALL_CONF to embed this file. U makes no changes.
There is no network setup, upgrade, user creation or interactive disklabel
editor yet. Native USB disk access after the BIOS boot is still absent.

Host tests validate the disk format, allocator, archive extractor, streaming
image validation, block batching and BIOS image layout separately. The
new IDE and USB smoke tests are intended to validate the installed system
and offline checker against disposable images; they require QEMU and makefs.
Marked installed roots now request writable FFS2 by default on normal boot.
The clean allocation audit must still succeed or the root remains read-only. Keep backups and use `boot -s`
for recovery. The current filesystem transactions do not guarantee recovery
from sudden power loss.

The interactive installer asks for a hostname (default `my.domain`). A custom
hostname is written and verified using the audited FFS2 mount before the boot
sector is activated. The default uses the unmodified prebuilt image.
The installer still has a single root account and no password authentication.
Do not use this build as a multiuser or security boundary.

## experimental full install

choose `F` at the ram installer menu or run `/sbin/install -F`

this erases the selected disk after confirmation and formats the largest aligned ffs2 partition allowed by the disk geometry

the first 16 mib is reserved for boot code and kernel storage

mbr is used through 2 tib and gpt above that boundary with primary and backup metadata

gpt requires working entropy and legacy bios boot with extended disk reads

the full install path extracts the base archive and checks the filesystem before activating boot code

this path is experimental and is not the four second prebuilt image installer

## full install performance

ffs2 formatting writes each cylinder group backup and initial inode table in one contiguous transfer and reports progress

full installation defers the empty filesystem offline check until after extraction and hostname configuration

writable mount allocation validation and the final offline ownership check remain mandatory before boot activation

archive files are written in 32 kib transactions with contiguous sector batching and existing dirty marker flush and rollback ordering

standalone newfs still checks by default the explicit internal install flag -I defers that check

rotational disks still require metadata writes across the entire filesystem and installation speed depends on seek latency

rollback snapshots for contiguous sectors are read together before staging changes

regular file reads accept up to 32 kib and the archive input buffer uses the same size

the full installer creates files with their final writable mode where possible and avoids redundant chmod and per file fsync calls

all ffs allocation transactions retain their dirty marker and flush ordering and the target is flushed on unmount before the offline check

standalone setextract retains its per file fsync behavior
