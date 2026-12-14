# storage

ufs1 is the preferred read only root filesystem with ext2 as a fallback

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

## limits

storage is read only and uses 512 byte logical sectors

ahci supports one controller and up to four sata devices with one outstanding command per device

no ncq hotplug atapi filesystem writes ufs2 symlinks or full unix permission enforcement yet

gpt uses the primary header and 128 byte entries with at most 128 partitions

bsd labels are little endian version 0 or openbsd version 1 at sector 1 with 512 byte sectors

only use disposable qemu disk images until runtime testing is complete

format references

- https://github.com/openbsd/src/blob/master/sys/sys/disklabel.h
- https://github.com/openbsd/src/blob/master/sys/ufs/ffs/fs.h
