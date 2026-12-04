<!-- Project9 contributions are under ISC. See LICENSE for scope and upstream terms. -->

# Building Project9 dev releases

From the source directory, run `make release`. The build stages the base
tree in `build/i386/rootfs/`, builds the i386 SDK, and writes
the i386 release to `release/dev/`.
Use `RELEASEDIR=path/to/directory` for a different output directory.
Older architecture-specific output directories can be moved out of
`release/` once you have kept any guest data you need.

| File | Contents |
| --- | --- |
| `base.tar.gz` | Mandatory system executables, configuration, directories and required notices |
| `editors`, `network`, `x11`, `xterm`, `utilities`, `manuals`, `oksh` `.tar.gz` | Individually selectable optional sets |
| `sets.info` | Versioned allocation estimates (4 KiB blocks and inode counts per set) |
| `sdk.tar.gz` | Headers, libc.a, libm.a, crt0.o, and the linker script |
| `install.img` | BIOS disk with the i386 kernel, ext2 filesystem, and the live installer |
| `SHA256SUMS` | Checksums of the image, all nine archives and size metadata |

The lists in `tools/sets/` specify each path and whether it is a
directory, file, or approved symbolic link. Missing and unexpected paths fail the build.
Regular executables in `/bin`, `/usr/bin`, and `/usr/X11/bin` must be
stripped i386 ELF32 executables no larger than 64 MiB, except for the
session frontend `/usr/X11/bin/startx`, which must begin with `#!/bin/sh`
followed by a newline and is packaged with mode `0755`. The four package
commands are static ELF launchers; their fixed internal scripts under
`/usr/libexec/pkg` must have the same shell header and are mode `0644`. The `x11` set includes the TinyX ELF32 server, FVWM, session tools and standalone X clients; `xterm` remains a separate dependent set. Repository package archives are built separately and are not embedded in the image.
The installer metadata is now `P9SETS3`; older set lists are rejected.
The release removes the retired Window Maker, separate FVWM and browser archives. NetSurf is an optional signed package. SDK dependency sidecars (`.d`) are host build products, not release inputs.
`tools/installer_sets.py` partitions the complete root manifest into disjoint
sets and validates parent-directory dependencies. Update the manifest and
classification after adding files. All sets and `sets.info` are copied into
the live image and covered by its checksum list. The live desktop remains
complete. `base.tar.gz` is now minimal; older releases used it for the whole
desktop. Do not combine old and new archives or installer binaries.

Third-party packages use a separate signed repository format; see
[package infrastructure](packages.md). They do not replace base installation sets.

The tar sets use sorted paths, normalized ownership and modes, and
`SOURCE_DATE_EPOCH` when provided. Identical staged contents produce
identical archives. The release filesystem uses fresh
ext2 identifiers and an account-database seed.

```sh
cd release/dev
sha256sum -c SHA256SUMS
```

## Live boot and installation

Use `install.img` from this release for either QEMU or a physical PC.
Copy the release image before using it as a writable VM disk.

```sh
cp release/dev/install.img install.img
qemu-system-i386 -m 512 -serial mon:stdio -drive file=install.img,format=raw
```

Choose **Disk** for a normal writable disk session or **Live disk** for
writable media with the installer enabled. Both use native
block storage and do not copy the filesystem into RAM. **RAM rescue**
loads the ext2 partition into RAM and keeps the source unchanged; it
accepts an image up to 128 MiB. See the [boot guide](boot.md).

On a physical PC, use a disk imaging tool to write `install.img` as a
raw image to the whole boot device. This overwrites the selected device.
Select the device in the firmware boot menu with legacy BIOS boot
enabled. For USB media, try **Live disk** on supported OHCI/EHCI
controllers. Direct modes require working native reads, writes and cache
flushes. If unavailable, use **RAM rescue**. Direct modes persist changes
on the source media; make a backup and do not unplug it while running.

For physical installation and the disposable disk test workflow, see
[Project9 installer](installer.md).

### Installation performance

RAM rescue reads up to 127 sectors per BIOS transfer when conventional memory
allows, falls back to smaller requests on BIOS errors and shows copy progress.
The installer provides arrow-key disk, layout and set selection; a 2 GiB system
partition is available on larger disks to reduce formatting and checking time.
Full disk and custom MiB layouts remain available. All layouts erase the existing partition
table and require an exact target confirmation. Extraction uses a larger cache
and groups checkpoints only on the authorized installation volume; the undo
journal, final synchronization, offline check and bootloader-last ordering remain
enabled.
