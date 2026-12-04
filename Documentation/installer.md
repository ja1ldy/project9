<!-- Project9 contributions are under ISC. See LICENSE for scope and upstream terms. -->

# Project9 dev installer

The release image has a curses terminal installer at `/install` (also `/bin/install`). It reads the
installation sets from `/sets`, verifies their SHA-256 checksums, prepares
an ext2 (default) or explicitly selected experimental RockFS v2 partition,
extracts the mandatory base and selected optional sets, configures the system,
and makes the target disk bootable. The checksums detect damaged files and depend on a trusted
release image.

## Test in QEMU

From the source directory, run these commands. The second command creates
a new blank disposable image and fails if the path already exists.

```sh
(cd release/dev && sha256sum -c SHA256SUMS)
python3 tools/install-target.py test-target.img --mib 256
qemu-system-i386 -m 512 -display none -serial mon:stdio \
  -drive file=release/dev/install.img,index=0,format=raw,snapshot=on \
  -drive file=test-target.img,index=1,format=raw
```

Press **2** for direct Live disk at the boot menu. Option **3** loads the
root filesystem into RAM. RAM rescue can initialize entropy from a supported virtio RNG or trusted jitter source.
The snapshot drive option keeps the test source image unchanged in QEMU.
Set the live-session root password
when prompted, sign in, and run these commands in Project9.

```sh
sysctl hw.disknames
sysctl hw.bootdisk
/install
```

The installer requires an interactive terminal of at least 60 columns by 18
rows. Color terminals use a blue backdrop, centered gray dialog panels,
highlighted selections and an ASCII border; monochrome terminals use the
same layout with standout selection. The native graphical console is the
visual reference. Disk commands retain their text progress and diagnostics. On the native console it uses the `project9` terminal description when
`TERM` is unset or empty. To see the terminal type inherited by programs, run
`env | grep '^TERM='`. Use Up/Down and Enter to select an available disk, or
type its name (e.g. `hd1`). Select the ext2 layout (default) with Up/Down and Enter. RockFS v2 layouts
are visible in the same menu but remain experimental; use them on disposable
test disks only. The typed `rfs` and `rfs-small` shortcuts remain available. New RockFS formats include a full-sector
checksum table; formatting and offline checking read the entire filesystem,
so use a small disposable target for qualification. On disks with sufficient room, a 2 GiB system partition is selected initially;
choose the full disk layout if desired. Enter `ext2 N` or `rfs N` for a
single system partition of N MiB (at least 16 MiB, subject to capacity and
filesystem overhead). All layouts erase the existing partition table.
Enter a hostname or press Enter for `my.domain`.

Choose an installation profile or `custom` (see below). Use arrow keys and
Space to toggle custom components, or type their names. Enter accepts the
selection. The installer
reads the checksummed `sets.info` allocation estimate and rejects selections
that exceed the available data blocks or inodes, including filesystem
metadata, journal and RockFS sector-checksum reservation. The estimate is
conservative, not an exact prediction of used disk space. If even minimal
does not fit, cancel and select a larger partition or disk.

Choose `manual` (default, no automatic IPv4 configuration), `dhcp`, or
`static`. Static requires an IPv4 address, contiguous netmask, optional
on-subnet gateway, and optional DNS server; enter `0.0.0.0` for no gateway
or DNS. Configuration is written to the installed `/etc/net.conf`, not the
live system. Server profile does not enable any listening service.

At the account screen, press `p` to set the installed root password and
optionally create a local user with a primary numeric GID. The optional
administrator choice grants that user full root command access through
doas; the default is no. Passwords are hidden and confirmed. A mismatch allows retry or Escape to cancel without writing the target. Press `n` or
Enter to defer setup. Review the selected components and network settings,
then press Enter for the final disk summary. Type exactly `erase hd1` to
confirm. Escape, a wrong confirmation, a changed disk, or a failed checksum
cancels before partitioning. Once writing starts, Ctrl-C, SIGTERM and SIGHUP
request cancellation after the current child operation; the installer reaps
it, attempts to unmount, and skips remaining operations. A forced kill, power
loss or hardware failure cannot guarantee cleanup. If cleanup fails, reboot
the live media before retrying; do not boot an incomplete target.
Boot code is published only after selected sets are extracted, configuration
is written, and the synchronized, unmounted filesystem passes its check.
After the success dialog, press Enter to exit, then run `poweroff`.
Boot the installed disk by itself to test persistence.

```sh
qemu-system-i386 -m 512 -display none -serial mon:stdio \
  -drive file=test-target.img,index=0,format=raw
```

Press **1**, set the installed system's root password if setup was deferred, sign in, and run
`usertests` if the utilities set was installed. Run `poweroff` to shut down. The installed system has its
own fresh account database.

## Installation profiles and optional components

| Profile | Sets in addition to mandatory base |
| --- | --- |
| `minimal` | None; console tools, PKSH, ed, account/storage tools, network startup and diagnostic tools (`dhclient`, `ifconfig`, `route`, `ping`, `host`), `pfetch`, package commands and required notices |
| `desktop` (default) | All optional sets except SDK |
| `server` | Editors, network utilities, system utilities and manuals; no desktop or SDK |
| `development` | All optional sets including SDK |
| `custom` | Starts with base; type a component name to toggle it, Enter to accept |

| Component | Contents / dependencies |
| --- | --- |
| `editors` | nvi, neatvi and vi/ex/view links; ed stays in base |
| `network` | Optional IPv4 administration, diagnostics and client tools; dhclient, netstart and pkgfetch stay in base |
| `x11` | TinyX, startx, xinit, FVWM, standalone X clients, fonts and configuration |
| `xterm` | Terminal emulator; requires x11 |
| `utilities` | pfetch, top, usertests, stability and other diagnostics |
| `manuals` | man, apropos and manual pages; legal notices remain mandatory |
| `oksh` | Separate native `/bin/oksh` binary from the existing port; does not replace `/bin/pksh` |
| `sdk` | Development headers, libraries, startup object and linker script under `/usr` |

Adding a dependent component adds its prerequisites; removing a prerequisite
removes dependent components. No file belonging to an omitted set is
extracted. The installed shell remains the release's PKSH selection
(default legacy). The base profile selects ed when vi is absent. Every installation with X11 includes FVWM, the default session.
Console-only profiles need no window manager. NetSurf is an optional repository package; after configuring networking, run `pkg_add netsurf` once it is published, and use `netsurf -f x` in an X11 session. The X11 set includes standalone clients. A minimal system may install the separate tinyx, xbase, fvwm and xapplications packages after repository publication. See [desktop](desktop.md). Window Maker is not shipped
in the release; it is available as an optional port build and can be published separately. Manuals may describe tools not installed. This is
installation-time set selection, not a runtime package manager. An upgrade
wizard, preserving arbitrary existing partitions, GPT and multi-partition
layouts are not supported. Do not mix sets from different release builds.

## Install on a physical BIOS computer

Build a fresh release and write its entire `install.img` to a spare USB drive
using a trusted imaging tool. This destroys the USB contents. Boot option 2
**Live disk** and sign in as root. Run `sysctl hw.disknames` and `fdisk sd0`
(or `fdisk hd0` for ATA) to inspect the detected internal drive. Run `/install`,
select the internal drive by its name and capacity, and confirm the exact
`erase sd0` or `erase hd0` phrase. All existing target partitions and data
are lost. Disconnect unrelated disks before booting when practical.

The full disk layout uses almost the entire selected disk. The optional fast
layout creates a 2 GiB partition and leaves the remaining space
unallocated; a custom MiB size is also available. All reserve 5 MiB for BIOS boot code and alignment and 4 MiB
inside the partition for the native journal. A short final
block group may be omitted if it cannot contain its own metadata. The newfs
progress reports group initialization. Formatting writes are batched without
per-request cache flushes. Barriers keep the old superblock invalidation
and new clean superblock publication ordered. Mount and boot publication
refuse pending format writes. The installer runs its full offline check
after extraction and unmount rather than checking the fresh filesystem twice.
The installer target uses a separate approximately 510 KiB data cache and
groups journal checkpoints across up to 128 operations, subject to the journal
record threshold. Normal mounted volumes keep their existing cache and policy. Explicit sync
and unmount force the final checkpoint before the offline check and bootloader.
Large drives take longer to format
and check than the small original test images. After success, power off,
remove the USB and boot the internal disk. The first boot sets the root
password if account setup was deferred. Do not use the same USB as both installation source and target.
A separate supported USB drive connected at boot can be selected, but USB
installation is experimental. Do not unplug or replace any drive during
installation.

Current storage geometry is MBR with 32-bit sector addresses and 512-byte
logical sectors (up to just under 2 TiB); disks whose reported capacity
saturates that range are refused rather than silently truncated. ATA devices
without LBA48 are limited by their actual LBA28 addressability. The 128 MiB
installer cap is removed. The signed file offset ABI still limits individual
files to just under 2 GiB. GPT, UEFI and 4Kn media are not supported.

## Commands and boundaries

| Command | Test release behavior |
| --- | --- |
| `sysctl hw.disknames` | Lists ATA AHCI and USB disks, identifying the boot disk, active volumes, and explicitly authorized targets when available |
| `sysctl hw.bootdisk` | Reports the native disk name or the BIOS drive number |
| `fdisk -iy hd1` | Explicitly authorizes and erases the named inactive disk with one aligned Linux-type MBR partition |
| `fdisk -iy -m 2048 hd1` | Explicitly erases the same target but limits partition 1 to at most 2048 MiB |
| `newfs hd1p1` | Creates a multi-group ext2 partition with 4096-byte blocks |
| `fsck hd1p1` | Checks this ext2 layout offline, including inode links, directory ancestry, and block ownership |
| `mkfs.rfs hd1p1` | Creates a native RockFS v2 partition with 4096-byte blocks, metadata and full-sector checksums |
| `fsck.rfs hd1p1` | Checks an inactive RockFS v1/v2 partition, including all enabled sector CRCs; never writes or repairs |
| `rfsinfo /` | Reports mounted RockFS version, counts and checksum features |
| `fsck -y hd1p1` | Rebuilds the bitmaps and free counts and marks the volume clean when the inode and directory checks pass |
| `mount hd1p1 /mnt`, `umount /mnt` | Mounts the installer partition through VFS and refuses to unmount while it is in use |
| `pax -rzf archive.tar.gz -C /mnt` | Extracts Project9 gzip-compressed USTAR sets with their modes. Use `/mnt/usr` for the SDK. `tar -xzf` uses the same implementation |
| `sha256 -C SHA256SUMS` | Checks tagged BSD or untagged digest lists with hexadecimal or Base64 digests |
| `installboot /sets/xv6.img hd1` | Copies the BIOS, BTX, and kernel payload, checks the target superblock, and commits the boot record last |
| `sync`, `reboot`, `halt`, `poweroff` | Synchronizes filesystems and uses the platform reset or shutdown path |

Installer disk names are kernel inventory aliases. The utilities accept
`hd1p1`, `/dev/hd1a`, and equivalent SATA and USB spellings. The kernel checks
root credentials, requires a Live disk or RAM rescue session for raw operations, and
checks every write against the allowed sector range. The boot disk and active
volumes are protected. Exactly one identifiable boot disk is required.
Only one explicitly authorized target can be written. The kernel checks its
inventory and MBR fingerprint, probes the highest sector and flush support,
and revokes authorization when boot installation completes. A mounted target
can be changed through VFS; raw writes resume after unmount. `fdisk -iy`
is itself an explicit destructive command; prefer the interactive installer.
There is no disposable marker requirement. USB root and separate USB targets
are experimental.
BIOS USB boot into RAM remains available as a rescue option.

Run `make check-new-userland` for host pseudo-terminal tests of the installer
confirmation and failure paths. These tests simulate disk commands; the real
installation workflow requires the QEMU storage test or supported hardware.
`make check-large-storage` exercises authorization and multi-group formatting
and checking against sparse regular files, including a 320 GB geometry.

Archive extraction reports completed entries and extracted bytes, and the
installer reports numbered phases, elapsed seconds for each successful command
and total disk installation time. Extraction
uses 64 KiB writes on the installation volume while retaining undo journal
barriers and checks. Ordinary root writes retain the original transaction
size. These changes reduce checkpoint frequency but have not been timed on
physical hardware or in QEMU here.
