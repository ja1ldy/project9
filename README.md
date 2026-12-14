# project9

project9 is an independent minimalist amd64 operating system written in c and assembly

the kernel is written from scratch without xv6 code

## features

- native amd64 kernel
- bios bootloader
- physical and virtual memory management
- acpi and smp
- elf64 userspace
- vbe framebuffer
- 10x20 bitmap font
- serial console and ps/2 keyboard
- interactive bootstrap shell
- pksh based on oksh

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

## testing

```sh
make check
make smoke
make check-pksh
```

## license

[isc](LICENSE)

third party components retain their original licenses

see [documentation](Documentation/) for more information
