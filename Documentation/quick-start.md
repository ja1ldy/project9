<!-- Project9 contributions are under ISC. See LICENSE for scope and upstream terms. -->
# Quick start

Project9 runs on 32-bit x86 BIOS machines and QEMU. It is not a Linux
distribution, and its guest commands and driver support are deliberately
limited. Work with disposable storage and keep a recovery image.

## 1. Build

From the source root on a Linux build host with the dependencies listed in
[README](../README.md):

```sh
make -j4 ARCH=i386 PKSH=legacy SDK_TEST=1
```

The SDK test image is `build/i386/libc-install.img`. A regular build also
produces `build/i386/install.img` for the normal root. `make release`
creates a release and checksums; see [release](release.md). Keep local
configuration and guest files out of commits. Use a fresh build if the
source was copied from another host and dependency files refer to missing
compiler headers. Back up any valuable disk images before cleaning.

## 2. Boot safely in QEMU

```sh
qemu-system-i386 -m 256 -smp 2 -display sdl -serial mon:stdio \
  -netdev user,id=net0 -device e1000,netdev=net0 \
  -object rng-random,filename=/dev/urandom,id=p9rng \
  -device virtio-rng-pci,rng=p9rng,disable-modern=on \
  -drive file=build/i386/libc-install.img,format=raw,snapshot=on
```

Select Disk, Live disk or RAM rescue. Set the root password at the console
when requested and log in. The snapshot option discards writes when QEMU
exits. Use a separate disposable target for installation testing; see
[installer](installer.md). Boot with at least 192 MiB for the default RAM
rescue image; 256 MiB or more is recommended for desktop testing.

## 3. Physical USB boot

Use a disposable USB and follow the verification procedure in
[troubleshooting](troubleshooting.md#usb-flashing). Confirm the device
identity before every write. Do not write to your host system disk.
Select any numbered menu option. Eligible GM45 machines automatically
attempt the native switch; otherwise the system retains its framebuffer.
Use `boot fb=vesa` or `ram fb=vesa` at the loader prompt if needed.

## 4. First guest commands

```sh
id
sysctl hw.display
randomseed
ifconfig -a
libctest netpledge
startx
```

FVWM is the default window manager and is included in every X11 installation.
Exit the session before shutdown. Use `man` to read guest command help.
For manual Ethernet configuration see [networking](networking.md).
Run `libctest`, `stability hardening` and `stability smp` for qualification,
then `poweroff`. Direct-root changes persist unless using QEMU snapshots;
RAM rescue changes are lost when the machine restarts.
