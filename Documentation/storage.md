# storage

ufs1 is the preferred root filesystem with ext2 as a read only fallback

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

no ncq hotplug atapi ufs2 symlinks or full unix permission enforcement yet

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

regular files and directories can be created and removed below /tmp; data files are limited to one fragment (1024 bytes in the supplied image), and directory entries must fit existing directory space

only already split blocks are used; a full block is never split or freed, so the allocator may report no space despite free full blocks

open supports create, exclusive create, truncation and append in the experiment; cp creates a new small file, mv moves a small regular file to a nonexistent name, touch creates an empty file without updating timestamps, and mkdir, rmdir and rm have basic operand support

allocation operations stage bounded sector changes and restore original sectors on reported io failure; a dirty primary superblock disables allocation on the next boot if a transaction was interrupted. this is not journaling or crash recovery. do not use real disks

make smoke-alloc and make smoke-alloc-ahci exercise allocation and inspect the persisted directory entries, data and allocation deltas on the host. the audit is not a complete fsck
