# Project9

Project9 is an independent 32-bit x86 Unix-like operating system derived from
xv6. It uses a native kernel and C library, a BIOS bootloader, journaled
ext2 and experimental RockFS filesystems, and an optional X11 desktop.

## Branches

- `stable` (default): public maintenance baseline and qualified updates.
- `current`: active development and experimental changes.
- `main`: historical development baseline.

Use `git switch current` for development. Milestone tags identify specific
development snapshots; they do not imply independent security review or
physical hardware qualification.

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
qemu-system-i386 -m 512 -smp 2 -display sdl -serial mon:stdio -netdev user,id=net0 -device e1000,netdev=net0 -object rng-random,filename=/dev/urandom,id=p9rng -device virtio-rng-pci,rng=p9rng,disable-modern=on -drive file=release/dev/install.img,format=raw,snapshot=on
```

The BIOS menu offers disk, live disk and RAM rescue boots. RAM rescue copies
the 128 MiB live root into memory. Use disk boot for larger installed roots.
All three choices automatically try native modesetting on eligible GM45
hardware; other GPUs retain framebuffer fallback. At the loader prompt,
`boot fb=vesa` or `ram fb=vesa` skips the kernel mode switch.
Set a root password on first boot, log in, and run `startx` for FVWM.
FVWM is also available via `startx --fvwm`. The default hostname is `my.domain`;
root's default shell prompt is `my#`. Use `man pksh`, `man install`, and
`man startx` for the relevant interfaces.

To install onto a separate disk, follow the [installation guide](Documentation/installer.md).
The installer overwrites the selected disk after explicit confirmation. Use a
separate target image for emulator testing; do not use global QEMU `-snapshot`
if the installation must persist. Never use a valuable disk for a first test.
For installer testing, choose RAM rescue (option 3) with 512 MiB of RAM
and run `/install` as root. Normal disk boot does not authorize installation.

## Installation profiles

| Profile | Contents |
| --- | --- |
| Minimal | Console, PKSH, ed, accounts, storage, network startup and signed package tools |
| Desktop (default) | Editors, networking, X11 with mandatory FVWM, xterm, utilities, manuals and oksh |
| Server | Editors, network utilities, system utilities and manuals |
| Development | Desktop components and development SDK |
| Custom | Mandatory base and individually selected optional sets |

EXT2 is the default. RockFS v2 with full-sector checksums is opt-in and
experimental. Installation supports one destructive MBR system partition;
in-place upgrades and existing partition preservation are not supported.
Use matched archives and installation media from the same release.

## Current system

- i386 SMP kernel, PS/2 input, framebuffer console and ACPI shutdown.
- Experimental Intel GM45 firmware scanout validation, frame counter, LVDS
  panel/EDID diagnostics and bounded PWM brightness adjustment; VBE fallback
  and software rendering. See [GM45 panel support](Documentation/stability-update-22b.md).
  Eligible hardware automatically attempts the experimental
  [1366x768 GM45 fixed-panel switch](Documentation/graphics.md);
  the `fb=native` firmware-mode override and `fb=vesa` recovery remain available.
- Ext2 root with a private undo journal, ATA/AHCI and selected USB storage.
- Experimental RockFS v1/v2 root images, v2 metadata and full-sector checksums, journal-integrated directory, indirect block and file-data integrity, redundant primary header, native formatting and checking, reference-backed copy-only recovery and read-only rescue.
- IPv4 networking, DHCP, DNS, TLS clients and an optional NetSurf browser package. The experimental [IPv4 flow filter](Documentation/firewall.md) blocks unsolicited new inbound flows by default.
- Native pksh with bounded command substitution, field splitting, pathname
  expansion, job status, history and completion; nvi, Unix utilities, libc
  and development SDK.
- Native text installer with minimal, desktop, server, development and custom profiles, optional application sets, capacity checks, and manual, DHCP or static IPv4 configuration.
- Separate selectable native oksh 7.9 binary and optional default shell build (`make PKSH=oksh`); see [shell port](Documentation/oksh.md).
- TinyX, FVWM and xterm; additional X clients and Window Maker are optional repository packages.
- Real, effective and saved credentials, supplementary groups and restricted native `doas`.
- Opt-in kernel syscall restrictions with [pledge](Documentation/pledge.md), including IPv4 and Unix-domain socket promises, and [unveil](Documentation/unveil.md) regular-file object restrictions.
- Compiler stack canaries, kernel stack guard pages, stack and mmap randomization, and POSIX signal restart for supported blocking operations.
- CPUID-gated SMEP on supported CPUs, sparse validated ELF loading, rejection of writable-executable ELF segments, and restricted process layout disclosure.
- Shared supervisor page tables, bounded active process scans and reclaimable installer cache; native `stability perf` measurements.

The i386 kernel has a 1984 MiB non-PAE direct-map ceiling. The default
instruction baseline is i486. Hardware support is limited;
UEFI, GPT, amd64 and full POSIX compatibility are not provided. The X server
can run as the local console user without root. The restricted `doas` interface is not an OpenBSD port
and has not received independent security review. See [accounts](Documentation/accounts.md).

## Verification

Update 17 was tested by the maintainer in QEMU with native minimal EXT2
and desktop RockFS installations, independent boot, persistence and offline
filesystem verification. The minimal system reported 5760 KiB of used RAM
with two CPUs and 256 MiB of guest RAM. The WPrefs font panel and TinyX
window-operation fixes passed desktop regression testing on the rebuilt
system image. Physical installation qualification, installer serial redraw
and unexpected X server exit recovery remain open.

```sh
make check-installer-sets check-new-userland check-xsession
make check-rockfs check-native-journal check-ext2-buffer check-large-storage
python3 tools/windowmaker-font-test.py
python3 tools/tinyx-image-test.py
```

Update 18 passed host and QEMU security regressions and the maintainer
reported successful ThinkPad SL510 desktop and system tests. Update 19
retains the original PKSH interpreter with selected oksh-derived behavior.
Run `make check-pksh check-pksh-tilde check-pksh-interpreter` on the host
and `pksh /usr/share/doc/pksh/smoke.sh` on a disposable guest. The maintainer reported successful native smoke, job control, libc, SMP,
firewall, desktop and reboot tests in QEMU and on the SL510. Update 20
adds kernel hardening. The maintainer reported successful QEMU runs with
256 MiB and SMEP, 32 and 10 MiB without SMEP, and all 16 SL510 checks
for commit `ac7f8941`, including the console and ELF fixture fixes.
Update 21 reduces allocator overhead; native qualification is pending.
Run `make check-performance check-kernel-hardening check-sandbox` and
`libctest execsecurity`, `stability hardening`, `stability smp` and `stability perf`.

See [testing](Documentation/testing.md) for additional regressions.

## Documentation

Start with the [documentation index](Documentation/README.md), including
[quick start](Documentation/quick-start.md), [networking](Documentation/networking.md),
[graphics](Documentation/graphics.md), [troubleshooting](Documentation/troubleshooting.md),
and the [development guide](Documentation/development.md).

| Topic | Reference |
| --- | --- |
| Architecture and tradeoffs | [Design](Documentation/design.md), [layout](Documentation/layout.md) |
| Boot, hardware and storage | [Boot](Documentation/boot.md), [hardware](Documentation/hardware.md), [ext2](Documentation/ext2.md), [RockFS](Documentation/rockfs.md), [recovery](NATIVE-RECOVERY.md) |
| Build and install | [Release](Documentation/release.md), [installer](Documentation/installer.md) |
| Userspace | [Accounts](Documentation/accounts.md), [shell](Documentation/userland.md), [libc](Documentation/libc.md), [terminal](Documentation/tty.md) |
| Desktop | [X11](Documentation/desktop.md), [Window Maker](Documentation/windowmaker.md), [NetSurf](Documentation/netsurf.md) |
| Tests and measurements | [Testing](Documentation/testing.md), [benchmarks](Documentation/benchmarks.md), [build diagnostics](Documentation/build-warnings.md) |
| Stability development | [Update 21](Documentation/stability-update-21.md), [Update 20](Documentation/stability-update-20.md), [Update 19](Documentation/stability-update-19.md), [Update 18](Documentation/stability-update-18.md), [Update 17](Documentation/stability-update-17.md), [Update 16](Documentation/stability-update-16.md), [Update 15](Documentation/stability-update-15.md), [Update 14](Documentation/stability-update-14.md), [Update 13](Documentation/stability-update-13.md), [Update 12](Documentation/stability-update-12.md), [Update 11](Documentation/stability-update-11.md), [Update 10](Documentation/stability-update-10.md), [unveil](Documentation/unveil.md), [Update 9](Documentation/stability-update-9.md), [Update 8](Documentation/stability-update-8.md), [Update 7](Documentation/stability-update-7.md), [Update 6](Documentation/stability-update-6.md), [Update 5](Documentation/stability-update-5.md), [Update 4](Documentation/stability-update-4.md) |
| Development | [Contributing](CONTRIBUTING.md), [style](STYLE.md), [AI policy](AI-POLICY.md), [security](SECURITY.md) |

Project9 contributions are licensed under ISC. The xv6 base and imported
components retain their own licenses; see [LICENSE](LICENSE) and the
component notices. This product includes software developed or owned by
Caldera International, Inc. and software developed by Bill Paul.
