<!-- Project9 contributions are under ISC. See LICENSE for scope and upstream terms. -->

# Ext2 root and data disks

Project9 dev mounts the ext2 partition of `install.img` at `/`.
The same disk carries the BIOS loader and kernel before the partition.
A separate ext2 data disk can mount at `/ext2` when that directory is
empty.

Experimental [RockFS v1/v2](rockfs.md) roots use the same filesystem engine but
a different primary superblock format. RockFS v2 may also reserve a journaled
sector checksum table before the undo log; ext2 layouts are unchanged. Ext2
remains the default. Do not use
external ext2 repair tools or alternate ext2 superblocks on RockFS images.

## Set up a disk

Run `python3 tools/ossetup.py` in a terminal. The setup menu uses ncurses. Configure the root size and block size, virtual
CPU count, guest RAM, display, and optional data image. Settings are
saved in `build/<arch>/project9.json`. New filesystem
settings apply at creation or migration.

Choose **Start Project9** to build and boot or **Build the boot and root
images** to build offline. Creating and migrating images requires Python
3.9 or later and e2fsprogs with `mke2fs`, `debugfs`, and `e2fsck`.
For unattended setup use `python3 tools/ossetup.py --prepare`.

The release and new local universal roots are 128 MiB total, including a 4 MiB
native undo journal. Both use 1 KiB ext2 blocks by default. New journaled
partitions may extend to the supported MBR and ext2 geometry. The native
installer uses 4 KiB blocks, multiple groups and the full usable disk.
Only optional RAM rescue requires a partition no larger than 128 MiB.
Existing unjournaled images retain their size and must be migrated explicitly.
A fresh disk uses a root password set
in setup or prompts for one at first boot. Select an existing separate
ext2 image in the wizard to use an earlier `/ext2` data disk.

## Migrate a previous installation

With QEMU stopped, put the old Project9 `fs.img` in the new source tree.
Choose **Start Project9**. The wizard imports `fs.img` into
`install.img` and keeps `fs.img` as the original. For an older xv6-fs
image, approve conversion. The guest accepts the existing password.
A v0.1 disk needs conversion to the Project9 v0.2 format with a previous
release before this step.

## Check a disk

With QEMU stopped, choose **Check disks** or run
`python3 tools/installimage.py --check path/to/disk.img`. The tool checks
the root partition of an install image or a standalone ext2 image.
The setup menu also checks a configured data image. Both use `e2fsck -fn`
for a read-only inspection. For a Project9 install image, it also checks
the ext2 clean flag and creator OS against the kernel mount policy.

Ext2 itself has no journal. Fresh Project9 images reserve a private native
undo journal outside the ext2 block range. Before overwriting sectors, the
kernel persists their old contents, then publishes the durable record count.
At a quiescent checkpoint it flushes filesystem changes and the clean marker
before clearing the journal. On boot it validates and replays pending records
in reverse order. RAM-live replay changes only the in-memory copy.

The protection is bounded, depends on reliable flushes and atomic logical
sector writes, and cannot fix unrelated damage or a corrupted journal. An
open unlinked file can delay a checkpoint. A full or damaged journal fails
closed, and recent uncommitted operations may be rolled back. Older images
and ordinary external ext2 data disks do not have this protection.

The optional `tools/qemu-safe.py` launcher adds host-side verification and
backups. For an offline repair copy, use `tools/installimage.py --recover-to`;
it replays pending native records before running e2fsck. Never force a clean
flag or run external repair on a pending journal without replaying it.
See [native recovery](../NATIVE-RECOVERY.md) and [recovery](stability.md).

## Measure filesystem I/O

```sh
sysctl kern.diskstats
sysctl vfs.ext2.stats
```

The disk counters report physical transfer requests, sectors, flush
commands, and I/O errors. The ext2 counters report sector-cache hits,
misses, and identical writes skipped. The counters are cumulative
since boot. RAM-live filesystem traffic appears in the ext2 counters
and bypasses the physical storage counters.

For a comparison, boot each build from its own copy of a clean test
disk and time `usertests` from its first line through
`ALL TESTS PASSED`. Keep the QEMU disk controller and host storage
the same. Time the installer from the confirmation until its
completion prompt to measure partitioning, extraction, checks, and the
boot payload together.

## Format support

The driver reads whole ext2 revision 0 and 1 disks with 1, 2, or 4 KiB
blocks, 512-byte logical sectors and 28-bit or 48-bit ATA LBA within the 32-bit sector ABI. Regular files use
signed 32-bit offsets and can contain sparse holes. Names can occupy up
to 255 bytes. Inodes can have hard links and symbolic links. An inode
with external extended attributes, an unsupported special file type,
or a UID or GID wider than 16 bits is unavailable. Indexed directories
are readable and their entries are protected from edits. Devices can
be opened only on the root disk.

The common path resolver enforces a 512-byte path buffer including the
terminator, rejects overlong components and malformed symbolic-link targets,
and requires a directory when a followed path ends in a slash. Legacy
filesystem components remain limited to 14 bytes without truncation. See
[Update 7](stability-update-7.md) for pathname compatibility details.

The BIOS install disk uses one Project9 MBR root partition. Native
storage support covers 512-byte ATA and AHCI devices and experimental
USB root via OHCI or EHCI mass storage with cache flush. RAM rescue
can also start from BIOS-supported USB drives. Ext3 and ext4 layouts
are outside the ext2 driver.

Revision 7 batches consecutive undo records into bounded writes. The original
record format and flush before header publication are unchanged. Native AHCI
uses up to 64 KiB of scatter gather DMA per command; ATA requests can carry up
to 64 KiB and USB requests retain their existing 4 KiB transport bound.

Journaled volumes coalesce home sector writes in the existing bounded sector cache.
Before a cache collision or a quiescent checkpoint, all affected undo records are
flushed and their count is published before any corresponding home write. Contiguous
home sectors are submitted in batches of up to 64 KiB. The clean superblock and
empty journal are published only after the data flush. Unjournaled volumes retain
the previous write through behavior. Full block overwrites of newly allocated file
data avoid redundant zeroing; partial blocks and indirect blocks are still zeroed.

Automatic checkpoints on the authorized installer target are grouped for up to
32 quiescent operation boundaries or until the journal reaches 1024 published
records. Explicit sync and unmount still force a durable checkpoint. The
normal root filesystem retains its per operation checkpoint policy. An interrupted
installation may lose the last uncommitted group and must not be booted.

## Installer cache lifetime (Update 21)

The 1021-slot installation write cache is allocated in page-sized chunks
only when an installation target is attached. A partial allocation is
rolled back and the installer uses its existing 257-slot volume cache
if the expanded cache cannot be allocated. The expanded cache is freed
on failed attachment and after a synchronized target unmount. The normal
root and data cache sizes are unchanged. Pending sectors are sorted with
a bounded in-place heapsort before the existing durable undo and home-write
batches. No journal ordering, flush requirement or disk format changes.
