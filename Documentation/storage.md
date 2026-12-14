# storage

primary legacy ide supports 512 byte sectors and lba28 or lba48 reads

ufs1 and ext2 use a common read only vfs with a sector cache and bounded partition reads

## test

create a separate ufs1 image on the host

```sh
mkdir -p build/root
printf 'hello\n' > build/root/hello
makefs -t ffs -o version=1,bsize=8192,fsize=1024 -s 16m build/ufs1.img build/root
build/storage-test build/ufs1.img
P9_ROOT_IMAGE=build/ufs1.img make smoke
```

for ext2 use `mke2fs -t ext2 -F -O none -d build/root build/ext2.img 16384` with a new disposable image path

attach the filesystem image as ide disk 1 and keep the bootstrap image as ide disk 0

use `ls /` and `cat /hello` in the bootstrap shell

## limits

only little endian 4.4bsd ufs1 and traditional ext2 are supported

ufs2, disklabels, journal replay, symlinks, writes and permission enforcement are not implemented

no disk based exec yet

legacy primary ide only

use disposable images in qemu only

host format reference https://github.com/openbsd/src/blob/master/sys/ufs/ffs/fs.h
