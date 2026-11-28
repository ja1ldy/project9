# Project9

Project9 is an independent 32-bit x86 Unix-like operating system derived from
xv6. It uses a native kernel and C library, a BIOS bootloader, a journaled ext2
filesystem, and an X11 desktop. The current tree is a development release.

## Build

GNU Make, GCC with i386 support, binutils, a host C compiler, Python 3.9 or
later, Perl, and e2fsprogs are required. On Debian arm64, install
`gcc-i686-linux-gnu` and `binutils-i686-linux-gnu` along with the host build
tools. The guest links its own runtime, not the host's libc. Make detects
available cross-compilers; override with `TOOLPREFIX=i686-linux-gnu-` if needed.

```sh
make -j4
make release
(cd release/dev && sha256sum -c SHA256SUMS)
```

Use `make V=1` for compiler commands and `CCACHE=` to disable compiler caching.
`make clean` removes build intermediates while preserving the local guest
image. `make full-clean` also removes local guest images and release files;
back up guest data first.

## Run

```sh
qemu-system-i386 -m 512 -smp 2 -display sdl -serial mon:stdio \
  -netdev user,id=net0 -device e1000,netdev=net0 \
  -object rng-random,filename=/dev/urandom,id=p9rng \
  -device virtio-rng-pci,rng=p9rng,disable-modern=on \
  -drive file=release/dev/install.img,format=raw,snapshot=on
```

The BIOS menu offers disk, live disk and RAM rescue boots. RAM rescue copies
the 128 MiB live root into memory. Use disk boot for larger installed roots.
Set a root password on first boot, log in, and run `startx` for Window Maker.
FVWM is also available via `startx --fvwm`. The default hostname is `my.domain`;
root's default shell prompt is `my#`. Use `man pksh`, `man install`, and
`man startx` for the relevant interfaces.

To install onto a separate disk, follow the [installation guide](Documentation/installer.md).
The installer overwrites the selected disk after explicit confirmation. Use a
separate target image for emulator testing; do not use global QEMU `-snapshot`
if the installation must persist. Never use a valuable disk for a first test.

## Current system

- i386 SMP kernel, PS/2 input, framebuffer console and ACPI shutdown.
- Ext2 root with a private undo journal, ATA/AHCI and selected USB storage.
- IPv4 networking, DHCP, DNS, TLS clients and a NetSurf browser.
- Native pksh, nvi, Unix utilities, libc and development SDK.
- TinyX, Window Maker 0.96.0, WPrefs, FVWM, xterm and X11 clients.

The i386 kernel has a 1 GiB direct-map ceiling. Hardware support is limited;
UEFI, GPT, amd64, full POSIX compatibility and secure general-purpose privilege
escalation are not provided. The X server normally requires root. This is not
an independently security-audited system.

## Documentation

| Topic | Reference |
| --- | --- |
| Architecture and tradeoffs | [Design](Documentation/design.md), [layout](Documentation/layout.md) |
| Boot, hardware and storage | [Boot](Documentation/boot.md), [hardware](Documentation/hardware.md), [ext2](Documentation/ext2.md), [recovery](NATIVE-RECOVERY.md) |
| Build and install | [Release](Documentation/release.md), [installer](Documentation/installer.md) |
| Userspace | [Accounts](Documentation/accounts.md), [shell](Documentation/userland.md), [libc](Documentation/libc.md), [terminal](Documentation/tty.md) |
| Desktop | [X11](Documentation/desktop.md), [Window Maker](Documentation/windowmaker.md), [NetSurf](Documentation/netsurf.md) |
| Tests and measurements | [Testing](Documentation/testing.md), [benchmarks](Documentation/benchmarks.md), [build diagnostics](Documentation/build-warnings.md) |
| Development | [Contributing](CONTRIBUTING.md), [style](STYLE.md), [AI policy](AI-POLICY.md), [security](SECURITY.md) |

Project9 contributions are licensed under ISC. The xv6 base and imported
components retain their own licenses; see [LICENSE](LICENSE) and the
component notices. This product includes software developed or owned by
Caldera International, Inc. and software developed by Bill Paul.
