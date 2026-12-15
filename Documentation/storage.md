# storage

ufs2 and ufs1 are supported as root filesystems with ext2 as a read only fallback

legacy ide uses pio and the ahci driver uses polled dma for sata disks

primary gpt and amd64 bsd disklabels are supported with bounds and checksum validation

## build

```sh
make check
make rootfs
make smoke-root
make smoke-ahci
```

on arm64 pass `TOOLPREFIX=x86_64-linux-gnu-` to make

rootfs needs makefs on the host and creates a disposable ufs1 filesystem in build/rootfs.img

use make run to boot with the root disk attached

## experimental writes

make smoke-write tests ata writes and make smoke-write-ahci tests sata writes

these create a separate disposable build/rootfs-rw.img with an opt in marker and an allocated test file

only recognized qemu systems mount the marked ufs1 image in experimental overwrite mode

writes use pio or polled dma and the sector cache is invalidated on every write

sync and fsync issue a hardware flush and power commands flush before shutdown

only allocated data in existing non executable writable regular files may be overwritten within their current length

## experimental metadata

make smoke-meta and make smoke-meta-ahci create a disposable image with a second opt in marker

before enabling metadata writes the kernel checks cylinder group geometry and free maps against the group and superblock summaries

the audit also identifies candidate free inodes and blocks but does not allocate or free them

metadata changes are restricted to existing non executable regular files immediately under /tmp with one link and no inode flags

append and resize are limited to a nonempty file occupying one already allocated fragment

rename is limited to a new name fitting the existing directory record in /tmp and does not replace files

chmod supports only ordinary non executable permissions

make run-meta boots a disposable snapshot for manual testing

normal images remain read only and regular file truncation redirection is not supported

this is not a complete fsck or a crash safe filesystem implementation

no allocation creation unlink directory creation cross directory rename or timestamp updates yet

an io error during a multi sector write can leave a partial overwrite

never add the opt in marker to a real disk or an untrusted image

## limits

normal storage mounts read only and uses 512 byte logical sectors

ahci supports one controller and up to four sata devices with one outstanding command per device

no ncq hotplug atapi or full unix permission enforcement yet

gpt uses the primary header and 128 byte entries with at most 128 partitions

bsd labels are little endian version 0 or openbsd version 1 at sector 1 with 512 byte sectors

only use disposable qemu disk images until runtime testing is complete

format references

- https://github.com/openbsd/src/blob/master/sys/sys/disklabel.h
- https://github.com/openbsd/src/blob/master/sys/ufs/ffs/fs.h

- https://www.tuhs.org/cgi-bin/utree.pl?file=NetBSD-5.0.2/sys/ufs/ffs/fs.h
- https://sources.debian.org/src/ufsutils/8.2-3/sys/ufs/ufs/dinode.h

## experimental allocation

make rootfs-alloc creates a disposable qemu image with .p9-alloc in addition to the existing write and metadata markers

allocation requires one little endian ufs1 cylinder group with eight fragments per block, a clean updated superblock, no journal, quota or snapshot flags, and matching legacy and wide summaries and fragment run counts

regular files and directories can be created and removed below /tmp; dense regular files can occupy up to twelve direct blocks (96 KiB with the supplied image), and directory entries must fit existing directory space

the allocator splits free blocks into fragments and coalesces released fragments back into full blocks. growth extends an available run in place or relocates the tail while retaining file data. new bytes are zero filled. indirect block allocation and directory expansion are not supported

open supports create, exclusive create, truncation and append in the experiment; cp creates a new regular file within the direct block limit, mv moves a regular file within the same limit to a nonexistent name, touch creates an empty file without updating timestamps, and mkdir, rmdir and rm have basic operand support

allocation operations stage bounded sector changes and restore original sectors on reported io failure; a dirty primary superblock disables allocation on the next boot if a transaction was interrupted. this is not journaling or crash recovery. do not use real disks

make smoke-alloc and make smoke-alloc-ahci exercise allocation and inspect the persisted directory entries, data and allocation deltas on the host. the audit is not a complete fsck

## ufs2

ufs2 is the planned default format for new installations after the writable allocator is ready

the reader supports little endian primary superblocks at 64 kib and uses 256 byte inodes with 64 bit fragment addresses

single double and triple indirect blocks sparse files and inline symbolic links are supported

make rootfs-ufs2 creates a disposable 64 mib image with a 10 mib test file

make smoke-ufs2 and make smoke-ufs2-ahci boot that image without enabling writes

make run-ufs2 opens an interactive guest

ordinary ufs2 mounts remain read only the experimental shared allocator is described below

the existing ufs1 installer and experimental allocation tests remain unchanged

the ufs2 format references are the netbsd ffs fs.h and ufs dinode.h headers

## unfinished shared write tree

this development snapshot extends the allocation experiment to both inode formats and all three indirect pointer levels

sparse writes directory growth and inode initialization use the existing bounded sector undo transaction

ffs2 allocation can search several cylinder groups but only the audited geometry with eight fragments per block and no cluster summaries is accepted

normal disk mounts and the ram installer remain read only writes are gated on qemu and the existing experimental markers and path restrictions

the audit checks allocation counters and bitmap summaries not complete ownership or directory connectivity it is not fsck

transactions can roll back reported io errors when the device remains writable they are not power loss atomic and oversized operations can fail before commit

native newfs fsck_ffs mount and an ffs2 default installation are not implemented
