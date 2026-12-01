<!-- Project9 contributions are under ISC. See LICENSE for scope and upstream terms. -->

# Stability update 16 — RockFS complete sector integrity

AI-assisted implementation and testing; apply to stability update 15.
The earlier redundant v2 image passed the user's QEMU read/write,
persistence, read-only zero-write and byte-identical header-repair tests.
This increment consolidates the remaining requested integrity work:

- Journal-integrated directory, indirect-block, file-data, inode-extension
  and free-sector CRCs using a checksummed table outside the filesystem and
  inside the undo journal's home-sector limit. The primary sector remains
  independently checksummed and redundant. The feature is v2 bit 1, requiring
  bit 0. Older formats remain unchanged and older kernels reject the new bit.
- Complete offline sector/table scans in both native `fsck.rfs` and the host
  checker, followed by structural checks. Native `mkfs.rfs` creates the new
  format. Host conversion opts in with `--block-checksums`; it grows a private
  terminal MBR partition rather than moving ext2 data. `rfsinfo` reports the
  feature through a new statvfs flag. Ext2 remains the default release format.
- Copy-only `repair-blocks` restores damaged home sectors from a separately
  verified matching-UUID/geometry reference only when their expected CRCs
  match. Damaged table sectors can be restored when payload or footer
  exactly matches the reference and all covered home sectors agree. Pending
  journals and damaged primary headers use the existing validated recovery
  commands. Ambiguous or missing recovery information is rejected. No in-place
  native repair, silent resealing or arbitrary reconstruction is attempted.
- Halt/reboot skip seed persistence on read-only and faulted roots, preserving
  the legacy root behavior (statvfs ENOSYS).

## Verification performed

14 host regression targets completed successfully: check-rockfs,
check-native-journal, check-ext2-buffer, check-large-storage, check-boot-root,
check-boot-logging, check-new-userland, check-sandbox, check-resource,
check-kstack, check-exec-security, check-signal-restart, check-reboot and
check-usb-storage. A combined run timed out at check-boot-root; the remaining
boot and userland targets completed on rerun. Both kernel/BTX builds and
changed native utility binaries linked. The installer binary linked too.
Bootstrap budgets were 1212 pages free for ext2/RockFS and 1207 for legacy,
versus 508 needed. No QEMU or e2fsck executable was available here. The
independent ext2 library test was available and passed. The Python image
codec tests mock the external e2fsck executable; the actual native checker
was exercised against sparse regular-file adapters. Native formatter and
checker tests cover one and three groups, older v1/v2 and full CRC 1/2/4 KiB
layouts, 128/256-byte inode records and data/table corruption.

The actual kernel filesystem tests exercised 836 new transaction crash
boundaries with directory changes, indirect pointers, 64 KiB file writes,
partial-sector updates and cache collisions. All recovered home sectors and
table bytes matched the original or committed image. A separate checksum
journal test exercised 76 crash boundaries including replay restarts and
malformed records. Earlier suites cover 802 buffered-write boundaries, 146
metadata boundaries, 62 redundant-header journal boundaries and 54 ordinary
journal boundaries. Seven Python RockFS tests cover feature geometry,
corruption detection, byte-identical data/table/header repair, stale and
ambiguous reference refusal and journal recovery. A shutdown host test
exercises the actual halt/reboot userland sources.

These are host tests, not actual sudden-power-loss or native guest results.
The full release and external e2fsck check of real guest-created images must
be verified on the user's host. Native installation, low-memory runtime,
performance and physical hardware qualification remain outstanding.

## Use and qualification

Apply over update 15. Run the host targets above and build the SDK test and
release images. With QEMU stopped, create a new disposable image:

```
python3 tools/rockfs.py create build/i386/libc-install.img build/i386/rfs-fullcrc.img --block-checksums
python3 tools/rockfs.py info build/i386/rfs-fullcrc.img
python3 tools/rockfs.py check build/i386/rfs-fullcrc.img
```

Boot the new image in direct disk mode, without snapshot for that disposable
root only. Check `rfsinfo` (sector checksums enabled), `libctest`, `libctest
inodepool`, `stability`, `stability hardening`, `stability smp`. Copy a file
larger than twelve filesystem blocks (for example `/bin/pksh`), compare it,
rename it, sync and poweroff. Check the image on the host, restart and check
persistence. Save a clean offline reference, test `boot ro`, attempted writes
and byte-identical image hash after poweroff. Test the new repair command on
intentionally damaged disposable copies only. Use matching boot/kernel files
when testing legacy ext2, v1 and earlier v2 images. The existing images are
not silently upgraded. Test native installation onto a small disposable
virtual disk before testing removable media. Do not use valuable disks.

## Limits

A CRC detects accidental corruption; it is not cryptographic authentication
or a source of lost data. Damaged data without matching reference bytes or
an intact undo record cannot be reconstructed. Recovery commands require
regular offline files and sufficient temporary storage, not live devices.
Full sector CRCs cost approximately 0.79% of filesystem bytes and extra
read/write/CPU work. Native formatting and offline checking read the entire
filesystem including free sectors, which can be slow on large disks. The
kernel checks accessed sectors, not every data sector at mount. The host
converter expands a 128 MiB root above the RAM-rescue cap; use direct disk
boot or build a smaller root with ROOT_MIB=124 before conversion if it fits.
The existing 32-bit offsets, MBR, atomic-sector and flush assumptions,
shared VFS and 4 MiB undo journal remain. See rockfs.md for the format and
recovery rules. This is implementation completion of the requested scope,
not a declaration of production-ready storage.
