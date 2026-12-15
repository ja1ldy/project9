# ffs1 and ffs2

The standard root, desktop and installer image recipes now select FFS2.
`ROOTFS_VERSION=1` selects FFS1 for the ordinary root and desktop recipes.
`rootfs-ffs1` is an explicit compatibility target. `INSTALL_FS_VERSION=1`
selects an FFS1 rescue filesystem, not the format of the installed root.
The BIOS boot region remains a fixed raw kernel image.

The shared driver recognizes FFS1 and FFS2 and uses 64-bit fragment addresses.
It reads and allocates all three levels of indirect blocks, supports sparse
files, lazy FFS2 inode initialization, multiple cylinder groups, directory
growth and bounded metadata transactions. An I/O failure can be rolled back
if the underlying device accepts the rollback writes. An interrupted commit
is not power-loss atomic. The primary superblock is marked dirty until the
transaction finishes.

## native tools

    newfs [-O 1|2] -y device
    fsck_ffs [-n|-y] device
    mount [-r|-w] device directory
    umount directory

The formatter defaults to FFS2. It supports a deliberately limited geometry
of 8192-byte blocks, 1024-byte fragments, 512-byte sectors and volumes from
2 MiB through 1 GiB. The formatter and checker share the kernel disk format.
The checker walks allocated inode trees and directories, checks block
ownership, and reconciles allocation maps, counts and backup superblocks
when ownership and directory structure are unambiguous. Invalid primary
superblocks, duplicate ownership, unsupported metadata, orphaned inodes and
structural directory corruption are refused rather than guessed at. This is
not a complete replacement for the BSD fsck_ffs implementation.

## devices and mounts

The namespace supports up to eight additional mounts. Open descriptors keep
their filesystem association. Mounting overlapping volumes is refused.
Unmount refuses open descriptors, working directories and child mounts.
Whole disk nodes include /dev/wd0 and /dev/sd0. Raw aliases add an r prefix;
MBR partitions append p1 through p4 and GPT partitions append g1 onward.
Disk I/O is seekable; P9_DIOCGINFO returns volume geometry. Writes to raw
nodes require an exclusive open in the RAM rescue environment and are denied
if the disk contains a mounted volume.

Read-only mounts are the default. Explicit writable mounts require a clean
supported geometry and are currently enabled in QEMU and RAM rescue mode.
Installed roots marked by the new installer are writable in QEMU after the
allocator audit; physical installed roots remain read-only. The legacy
experimental root markers continue to restrict allocation to /tmp.

## limitations

Writable operation is not unrestricted BSD FFS compatibility. Transactions
are bounded, arbitrary geometry and features such as snapshots are not
supported, hardlink creation and general directory rename are missing, and
there is not yet a complete permission or repair implementation. The host
formatter checker and shared-driver round trips use disposable images. Real
makefs interoperability and native guest execution require separate runtime
validation. Do not use this development code on valuable disks.
