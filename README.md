# project9

project9 is an independent minimalist amd64 operating system written in c and assembly

the kernel is written from scratch without xv6 code

the system includes native elf64 userspace a small libc pksh ffs1 and ffs2 filesystems ata and ahci storage and an x11 desktop

0.14b is an experimental development release

## build

on amd64

```sh
make -j4
```

on arm64

```sh
make TOOLPREFIX=x86_64-linux-gnu- -j4
```

## run

```sh
qemu-system-x86_64 -m 512 -smp 2 -vga std \
    -drive file=build/project9.img,format=raw,snapshot=on \
    -serial stdio
```

with a native root filesystem

```sh
make rootfs
make run
```

with the x11 desktop

```sh
make run-xbase
```

## install

```sh
make install-media
```

the installer writes a prebuilt ffs2 image with sequential disk transfers

the default root size is 64 mib

for a 1 gib root

```sh
make install-media INSTALL_ROOT_MIB=1024
```

the installer image is build/install.img

use spare media for physical hardware testing

## graphics

native intel gm45 lvds is detected automatically with vbe fallback

use boot -v for firmware graphics or boot -t for the text console

## installed system

use boot -w to opt in to experimental writable ffs2 on physical hardware

use boot -s for a read only recovery shell

the installer asks for the hostname with my.domain as the default

this version is still single user and does not provide password authentication

opendoas source is staged but not enabled until kernel credentials are implemented

## testing

```sh
make check
make smoke
make check-pksh
make check-gm45
make check-display-driver
make check-install-hostname
make check-fast-install
```

## license

[isc](LICENSE)

third party components retain their original licenses

see [documentation](Documentation/) for more information
