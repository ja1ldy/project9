<!-- Project9 contributions are under ISC. See LICENSE for scope and upstream terms. -->

# Experimental RockFS v1 and v2

RockFS (RFS) is an opt-in, ext2-derived root filesystem. The existing native
ext2 inode, directory, allocation, VFS and undo-journal implementations are
shared. Version 1 introduced a distinct checksummed primary header. Version
2 adds metadata checksums, allocation reference checks, offline tools and
installer selection. Update 15 adds an optional v2 redundant primary header,
copy-only header repair, strict read-only boot and non-root mount restrictions.
Update 16 adds journaled sector checksums, complete offline sector scanning
and reference-backed sector repair.
Ext2 remains the default; there is no automatic conversion. Use disposable images until native and hardware qualification.

## Disk format

All numbers are little endian. The primary superblock starts at byte 1024
of the partition. Its first 512-byte logical sector contains:

| Offset | Bytes | Value |
| --- | --- | --- |
| 56 | 2 | 0x3952, RockFS magic |
| 496 | 4 | 0x31534652, ASCII RFS1 (format-family tag) |
| 500 | 4 | 1 or 2, format version |
| 504 | 4 | feature flags (v1: zero; v2: bit 0 = redundant primary, bit 1 = sector CRC table (requires bit 0)) |
| 508 | 4 | IEEE CRC-32 of bytes 0 through 507 |

Version 2 additionally uses these otherwise reserved ext2 fields:

| Record | Offset | Bytes | Value |
| --- | --- | --- | --- |
| Primary group descriptor | 20 | 4 | CRC-32 of entire block allocation bitmap XOR zero-based group number |
| Primary group descriptor | 24 | 4 | CRC-32 of entire inode allocation bitmap XOR group number |
| Primary group descriptor | 28 | 4 | CRC-32 of first 28 descriptor bytes XOR group number |
| Allocated core inode record | 124 | 4 | CRC-32 of first 124 inode bytes XOR one-based inode number |

CRC uses the native journal polynomial and Python zlib.crc32 convention.
The position binding detects common accidental relocation errors; it is not
cryptographic authentication. All allocated inodes, including reserved
inode records, receive a checksum. Unallocated records are not authoritative.
An inode size greater than 128 is supported. Without the sector CRC feature,
its extension bytes, directory blocks, indirect blocks and file data have no
independent checksum. The optional sector CRC table covers them all. Inherited ext2 backup superblocks and descriptors are not
authoritative RockFS metadata. Do not mount or repair RockFS using an alternate ext2 header.

### Full sector integrity (v2 feature bit 1)

The feature is mandatory for newly native-formatted RockFS volumes and
optional for host-converted images. The v2 version number and all prior
formats are unchanged. Older kernels reject the unknown feature bit.

Let `H = blocks * (blocksize / 512)` be the count of filesystem sectors.
The checksum table begins at partition-relative sector H and has
`ceil(H / 127)` sectors. Each table sector contains 127 little-endian
32-bit entries and a CRC at byte 508. For filesystem sector S, entry
`S % 127` of table sector `H + S / 127` is IEEE CRC-32 of its full 512
bytes XOR S. Table sector index T is protected by CRC-32 of bytes 0..507
XOR T. The entry for filesystem sector 2 is zero because the primary
superblock sector has its own checksum and redundant copy. Entries past H
are zero. This covers directory and indirect blocks, all inode bytes,
allocation structures, regular file data, symlink blocks and free sectors.
Free sectors are checked too; corruption in them is not silently hidden by
allocation. No cryptographic authentication or automatic data redundancy
is implied by these CRCs.

The journal remains the final 8192 sectors. Its home-sector limit now
includes the checksum table and any unused alignment/last-group padding
between table and journal. Bounds must contain the entire table; padding
and unused journal records are not authoritative filesystem data. The
native formatter reserves the table inside the partition (about 0.79% of
filesystem bytes, plus any group/alignment padding) and initializes CRCs by
reading the entire filesystem. The host converter instead extends a terminal
MBR partition in a private copy; the ext2 filesystem block count is unchanged.
This avoids relocating any ext2 data. The original image is never resized.
A default 128 MiB root grows beyond the loader's RAM-rescue cap; use disk
boot, or build a smaller root (e.g. ROOT_MIB=124 if its contents fit) before
conversion for RAM-rescue testing.

Every filesystem sector read verifies the expected table sector and the
full data sector before copying bytes. Every changed sector first verifies
its old contents, stages the new data and updated table sector through the
same undo journal and commits both before clearing the log. The primary
sector follows the existing dirty/clean and redundant-header protocol.
No new per-volume checksum cache is required; the existing sector cache and
filesystem lock are shared, with two 512-byte scratch buffers. Cache hits
still verify CRCs. Mount checks metadata needed for geometry and root inode;
data are verified on access, not by a full scan during boot. An integrity
fault latches the filesystem faulted and prevents further writes. The
existing journal restores data and checksum sectors together, including
when interrupted while flushing cache collisions.

### Redundant primary (v2 feature bit 0)

The last sector of the 8192-sector journal reservation (journal-relative
sector 8191) contains an exact copy of the clean primary header sector. It
is outside both the filesystem and all 4095 undo record pairs. New v2
images and native formats enable bit 0; older v1 and v2 volumes remain
supported without the feature. Older kernels reject the new feature rather
than mounting it without maintaining redundancy. Use a matching new kernel
and bootloader. There is no automatic upgrade of existing volumes.

An idle journal requires both headers to be byte-identical. During a pending
transaction, the first undo record is authoritative; replay restores the
old primary, flushes it, restores the redundant header, flushes it, then
publishes the idle journal. Commit flushes the new clean primary and other
metadata, writes and flushes the redundant header, and only then clears the
journal. This adds one sector write and one flush per commit for the new
feature; old formats do not incur this extra write. The native formatter
invalidates both old header copies before writing new metadata, flushes the
new metadata, publishes the redundant copy and finally the primary.
An invalid idle header or mismatch is rejected at mount. Offline header
repair is deliberately explicit rather than guessing which copy to trust.

The base layout requires ext2 revision 1, creator OS 0, zero compatible
features, only the optional directory file-type incompatible feature, and
only optional sparse-super and large-file read-only compatible features.
Block sizes are 1, 2 or 4 KiB. RockFS requires the existing 8192-sector
(4 MiB) native journal outside the filesystem block range and optional checksum
table; geometry must match the declared feature layout. MBR and 512-byte logical sectors remain required. The signed
32-bit file offset ABI still limits individual files to below 2 GiB.

## Kernel enforcement and recovery

The kernel rejects an invalid primary signature, version, CRC or journal.
V2 validates group descriptor and bitmap CRCs, bitmap free counts and
reserved metadata allocation at mount. It validates inode CRC and allocated
inode membership before loading each core inode. Data and indirect block
references must be within data geometry and allocated in a verified bitmap.
The filesystem lock serializes all metadata changes. Allocation and free
operations verify the old maps, update bitmap and descriptor CRCs in the
same undo transaction, and seal updated inode and primary records.

The original clean superblock is the first undo record. The journal
validates every record before replay and restores that original sector last.
A runtime metadata or storage fault latches the volume faulted, preventing
further writes and returning an error from sync. Reads of valid objects can
still work; this is not a guarantee that all damaged data are readable.
Corruption at root mount prevents boot rather than trusting broken metadata.
Pending transactions are replayed at ordinary boot, including RAM-rescue copies.
The explicit read-only mode refuses pending transactions without replay.
Directory lookup rejects malformed names in encountered entries, and indirect
block mapping rejects repeated blocks along the current pointer chain. These
checks do not detect all possible cross-inode aliases; the offline checker
checks global ownership.
The existing flush and atomic-sector assumptions and journal capacity limits
remain. Corruption not covered by the undo log cannot be safely repaired by
recomputing checksums. Native fsck is deliberately read-only for RockFS.

## Host image tools

Stop QEMU before copying or checking an image. Build the usual SDK test disk.
The following creates an independent v2 image, keeping the original ext2
image unchanged:

```sh
python3 tools/rockfs.py create build/i386/libc-install.img build/i386/rfs-fullcrc.img --block-checksums
python3 tools/rockfs.py info build/i386/rfs-fullcrc.img
python3 tools/rockfs.py check build/i386/rfs-fullcrc.img
```

`create --version 1` selects the previous format. Omitting `--block-checksums`
creates the earlier redundant v2 format without growing the partition. Creation checks a temporary
ext2 partition with e2fsck -fn, validates metadata geometry, checks that
new checksum fields are unused, and seals the v2 metadata. `info` verifies
the primary header, redundant copy when enabled, boot UUID tag and idle
journal geometry. It does not scan the inode or allocation maps. `check`
validates every enabled sector CRC (including table CRCs and free sectors),
metadata CRCs and allocation counts, then neutralizes RockFS
extensions and removes the journal and optional checksum table from a
private scratch partition before running e2fsck -fn for
structural checking. It never runs e2fsck directly on the RockFS source.

For a pending transaction use:

```sh
python3 tools/rockfs.py recover damaged.img recovered.img
```

Recovery copies the input, validates all undo records, target uniqueness,
root UUID and original clean header, replays in reverse order and validates
the resulting copy with `check` before publishing a new output. It refuses
invalid records or checksum/structural failures.

For a damaged header with an idle journal and redundancy enabled, use:

```sh
python3 tools/rockfs.py repair-header damaged.img repaired.img
```

This restores the invalid copy from the one valid checksummed, matching-UUID
copy. It refuses a pending or invalid journal, two valid but unequal copies,
two invalid copies, a valid non-redundant primary and other metadata failures.
The output passes the full offline check before being published. For
unrelated sector corruption with intact recovery information, use a verified
same-volume reference image (a clean backup made with QEMU stopped):

```sh
python3 tools/rockfs.py repair-blocks damaged.img known-good.img repaired.img
```

Both images must have the full sector CRC feature, matching filesystem UUID
and geometry, valid idle journals and matching primary/backup headers within
each image. The reference must pass the full offline check first. A corrupt
home sector is copied only when the reference bytes match the expected CRC
in the intact target table. A damaged table sector can be copied only when
its payload or footer still exactly matches the reference and every covered
current home sector agrees with the reference table. A stale reference,
ambiguous table/data damage, unknown checksum, pending journal or invalid
header is refused; use the journal/header-specific commands first when
appropriate. No command recalculates CRCs to disguise corruption. CRC-32
cannot reconstruct lost bytes by itself, and deliberate checksum collisions
are outside this integrity model. The repaired copy must pass the entire
checksum and structural scan before publication.

The original and reference are never written. All output paths must be new. Tools require regular offline
images, advisory file locks and adequate temporary disk space (multiple
copies of the disk and partition). Do not attach source and its copy to the
same guest because the boot partition identity is retained.

## Native tools and installer

`rfsinfo [path]` queries mounted RockFS version, counts and checksum status
using Project9 statvfs flags, including redundant primary, sector checksums
(P9_ST_RFS_BLOCKCRC, 0x800) and mount options.
`mkfs.rfs partition` uses the existing native 4 KiB, 128-byte inode formatter and writes a clean v2 header only after the
metadata and sector checksum table are durable. Full-volume reading during
formatting and checking may be slow on large disks. It is destructive and requires the existing explicitly
authorized inactive installation target. `fsck.rfs partition` checks an
inactive v1 or v2 partition with supported geometry, including allocation
maps, inode references, block ownership, directory and link-count checks;
v2 also verifies the metadata CRCs and scans all filesystem sectors if the
new feature is enabled. It refuses pending journals and never repairs in
place. Host repair commands operate on copies.

The installer offers `rfs` and `rfs-small` in addition to the default ext2
layout. The existing disk authorization, target mount, archive verification,
account setup, offline check and final BIOS boot publication are reused.
The root kernel and boot-publication checks recognize both RockFS versions.
Normal release images remain ext2. The secondary `/ext2` mount remains ext2.
Non-root filesystem volumes already reject device inodes and report `nodev`; the installer target now also denies
pathname execution (`noexec`). `boot data=noexec` applies that restriction to
the secondary data volume. `exec` and file `access(X_OK)` enforce the policy;
directory search still works. All ext2/RockFS volumes report `nosuid`.
This is pathname execution control, not hardware NX or a guarantee against
interpreting readable scripts or executing copied/mapped bytes.

### Read-only root rescue

On an already initialized image with a root password and `/dev/console`,
enter `boot ro` at the loader prompt (or `ram ro`). The root must have a
valid clean header and idle journal. Both filesystem operations and the
root disk write interface reject writes. The secondary data volume is not
automatically mounted. Init skips persistent seed consumption, device
creation, network/service startup and socket cleanup. Halt and reboot also
skip saved-seed persistence on a read-only or faulted root; the legacy root
retains its previous behavior. Existing console I/O
and account authentication remain available; do not use this mode for first
boot password setup or desktop sessions. A trusted fresh entropy source is
still needed for randomized execs and canaries; the saved seed is not reused
without durable consumption. The legacy xv6 root kernel does not support
this mode and refuses the option. It is not a generic forensic whole-machine
write blocker: other explicitly authorized installation targets can still be
written. A corrupted root is rejected rather than executing unverified
filesystem contents; use offline recovery first.
Do not install RockFS onto valuable disks yet.

## Remaining limitations

The original and redundant v2 converted images have passed QEMU persistence,
read-only boot, zero-write verification and header restoration. The sector
CRC feature is host-tested; guest runtime, actual native installation,
performance and physical storage still require qualification. Generic mount
administration, online scrubbing, arbitrary repair without known-good
recovery information and larger file offsets remain outside this increment. Existing Unix permissions,
pledge, unveil, nosuid, fsync and storage protections are shared. A CRC is not
proof of integrity against deliberate forgery. Do not use ext2 tools directly
on RockFS or force a clean flag. The filesystem is experimental.
