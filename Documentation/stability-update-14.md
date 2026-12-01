<!-- Project9 contributions are under ISC. See LICENSE for scope and upstream terms. -->

# Stability update 14: RockFS metadata and native tools

AI-assisted contribution. Baseline: QEMU-verified stability update 13.
STYLE.md and AI-POLICY.md were reviewed before implementation.

## Changes

- Preserve ext2 and RockFS v1. Add opt-in v2 with per-group block bitmap,
  inode bitmap and descriptor checksums and allocated core inode checksums.
  Verify maps and allocation counters at mount, verify allocated references
  during inode and block lookup, and update checksums in the existing journal.
  Runtime detected faults prohibit further writes. See rockfs.md for the
  exact disk format, policy and limitations.
- `tools/rockfs.py create` defaults to v2; `--version 1` retains v1. Add
  `check` (CRC validation and e2fsck -fn on a neutralized scratch partition)
  and `recover` (all-record validation, copy-only reverse undo replay and
  structural checking before publication). Existing sources are not modified.
- Native `mkfs.rfs` shares the authorized 4 KiB newfs formatter and publishes
  the checksummed clean header last. Native `fsck.rfs` shares the ownership,
  directory, allocation and link checker; supports v1/v2, 1/2/4 KiB blocks
  and supported inode sizes, and refuses repair or pending journals.
- Native `rfsinfo` reports mounted version, metadata feature and free counts
  through new P9_ST_RFS and P9_ST_RFS_METADATA statvfs flags. All three
  utilities and manuals are in the base release set.
- Add experimental `rfs` / `rfs-small` installer choices, mount the
  explicitly authorized installation volume and validate the clean header
  and mandatory journal before final boot publication. Ext2 is still default.

## Executed host verification

21 selected regression targets passed: check-rockfs, check-native-journal,
check-ext2-buffer, check-boot-root, check-large-storage, check-new-userland,
check-sandbox, check-resource, check-kstack, check-exec-security,
check-signal-restart, check-boot-logging, check-reboot, check-doas-policy,
check-ipv4, check-usb-storage, check-random, check-pksh, check-pksh-tilde,
check-re and check-fb-render. The combined command timed out at framebuffer;
that final target passed when run separately. The new v2 tests cover 142
simulated metadata transaction crash boundaries in addition to the existing
802 buffered-transaction and 54 journal/replay crash boundaries. Corruption
of descriptors, bitmaps and core inodes, unallocated references and write
rejection after detected faults are exercised. Five Python tests cover
v1/v2 creation, checksum rejection and copy-only journal recovery. The
external e2fsck invocation is mocked in these tests.

Native formatter/checker sources were compiled as host programs with a
regular-file disk adapter, and tested on one- and three-group RockFS v2
images. Separate 1 and 2 KiB, 256-byte inode fixtures passed v1 and v2
native checkers. The existing ext2 tests also passed, including 2385 groups
(320 GB sparse geometry) and independent libext2fs checks. Installer
pseudo-terminal tests exercise full and small RockFS selection, formatting
and checking failure paths, and the existing ext2 workflows. Boot publication
rejects invalid RockFS CRC, missing/pending journal and wrong boot identity.

Both native i386 EXT2/RockFS and legacy filesystem kernel/BTX images compiled.
The three new utilities, installboot, installer and native libc regression
binary linked. Bootstrap tests passed: 1213 and 1207 available pages,
respectively, versus 508 required. No QEMU or e2fsck executable is installed
in this environment. A complete release build, actual e2fsck invocation,
real guest execution and physical storage behavior are not verified here.

## Native qualification

Apply over update 13, then run the normal build and release. Create a new
v2 image, inspect and check it with tools/rockfs.py, boot it in QEMU, run
rfsinfo and the full libc/stability suite, exercise file operations and
persist data across a clean guest poweroff on a disposable nonsnapshot copy.
With QEMU stopped, run the host check again. Test native fsck.rfs from a
separate live boot on an inactive test disk; test the installer using a
new blank disposable QEMU disk. Verify a clean boot of the installed disk.
Do not use a valuable physical disk. See rockfs.md and installer.md.

## Limits

The core on-disk format, journal integration, checksums, native tool and
installer paths are implemented, not fully qualified. Directory/indirect
block and file data CRCs, inode extension CRCs, backup-header recovery,
explicit read-only root rescue and nodev/noexec options, general corruption
repair and larger file offsets remain outstanding. A runtime fault blocks
writes, but a corrupted root mount is refused, not automatically repaired.
Ext2 remains the release default until sufficient native and physical tests.
