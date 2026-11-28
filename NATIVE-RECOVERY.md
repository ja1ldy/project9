# Experimental native crash recovery

Base: the user-tested `project9-e06c13d-crash-hardening.zip`, derived from
commit `e06c13dd6c5cc973ea14c663d2c366c104c72f2f`. This is not a new GitHub
checkout. The former separate live-image instructions are superseded.

## The problem and scope

The QEMU-safe launcher protects VM images only; it cannot protect a physical
PC during an unexpected power cut. Clean checkpoints by themselves reduce
but do not eliminate the risk of interrupted ext2 multi-sector updates.
The new kernel-level private undo journal in `fs/ext2/journal.c` uses the
existing ATA/AHCI sector I/O and cache flush functions. This is Project9's own
format and code, not ext3/JBD or a direct OpenBSD filesystem port. Like a
write-ahead log, it persists recovery information before modifying home
sectors. The existing kernel signal and desktop fixes are retained unchanged.

## Image format and recovery protocol

Fresh local and release universal root partitions are 128 MiB total:
124 MiB ext2 and a 4 MiB private log after the filesystem's last block. The
MBR partition includes both; ext2 cannot allocate the log. The header is
one 512-byte sector at `partition_sector_count - 8192`, with magic P9J1,
filesystem sector count, durable record count and CRC32. Each record consists
of a descriptor (magic P9R1, index, destination sector, data CRC, descriptor
CRC) followed by a 512-byte before-image. The maximum is 4095 distinct
sectors (just under 2 MiB of home data per uncommitted transaction).

1. Start a transaction from a clean ext2 superblock. Log the superblock's
   original sector before setting the dirty flag. All home writes pass
   through `diskio`, which logs before-images of previously unseen sectors.
2. Flush records, publish and flush the new count, then permit home writes.
   At a quiescent operation boundary, flush home data, write and flush the
   clean superblock, then publish and flush count zero (commit point).
3. Before root mount, validate the complete pending log, original clean
   superblock, geometry, bounds, record indices, checksums and uniqueness.
   Roll back in reverse order, flush restored data, clear and flush the
   count. Retain the header throughout rollback so restart is idempotent.
   Only then run the existing ext2 mount geometry and account-file checks.
   RAM-live recovery modifies only the RAM copy; it does not repair or write
   the physical source. Persistent boot performs recovery on the disk.

Journal I/O errors, exhaustion, malformed headers/records or unavailable
media fail closed. The kernel does not force the dirty flag to clean. An
invalid log may require offline recovery; CRCs detect accidental damage,
not a malicious person with physical disk access. Old logs retain previous
sector contents; there is no secure deletion or encryption. Ext2's normal
permissions are unchanged. Only root and the installer target are covered;
ordinary `/ext2` data disks and old unjournaled images are not journaled.
The native installer `newfs`, `fsck`, and boot publication checks recognize
the new format. The installer requires explicit authorization of a nonboot inactive disk.

## Build one universal image

Keep previous disk images backed up. Extract into a new directory rather than
reusing an old build directory. Existing full-sized unjournaled ext2 images
cannot be shrunk safely by simply installing a new kernel; the Makefile
refuses such a refresh. Use a new image and migrate files explicitly. No
in-place migration tool is supplied. A fresh image prompts for a password.

    make -j2 ROOT_MIB=128

One output `build/i386/install.img` contains the i386 kernel. `make live-image`
is only a compatibility alias for this output, not a second disk. Disk
partitions can span the supported 32-bit sector and ext2 geometry. The
journal tracks only sectors in the active transaction, not the whole disk.
Optional RAM rescue requires a partition no larger than 128 MiB. On supported PCs, write the complete image to a
spare boot device using a trusted disk-imaging tool (overwrites that device).
BIOS/legacy boot and supported ATA/AHCI controllers are required for native
persistent boot. Supported USB storage can boot directly; unsupported storage may be RAM rescue only.

## Test without QEMU-safe

    make check-native-journal check-boot-root
    qemu-system-i386 -accel tcg -cpu max -m 512M -smp 3 -vga std -serial mon:stdio -drive file=build/i386/install.img,format=raw,cache=writethrough

Use disposable test media. Boot disk, set a password and create a marker;
close QEMU, boot the same image directly. Repeat while writing data. The
kernel reports `ext2: native undo journal enabled`; if a pending transaction
is recovered it reports `rolled back interrupted native transaction`.

    python3 tools/storage-test.py --boot-smoke --media build/i386/install.img --qemu qemu-system-i386 --timeout 600

These disposable-VM tests include a deterministic pending log with a damaged
home superblock, native recovery in RAM (checking disk bytes unchanged),
and raw disk replay without host repair. The wider storage suite also tests
power cuts during filesystem changes, on disposable installer media.

`tools/installimage.py --recover-to NEW_IMAGE OLD_IMAGE` replays a valid
pending log on a private copy before using e2fsck; `--check` rejects a
pending log. The optional QEMU-safe wrapper retains its additional backup
and offline verification functions. Do not directly run another filesystem's
repair or write-mount tools on a disk with a pending native log. Legacy kernels
must not write journal-enabled images: they do not observe the recovery log.

## Verification and limits

The actual journal C implementation passed a host fault-injection harness at
54 logical-sector-write and flush interruption points (write-through and
write-back models), including restarted recovery. Corrupt header/record,
missing header, duplicate target and out-of-range target tests passed. Five
Python format/recovery tests, existing boot-root host tests, four image tests,
and three mocked QEMU-safe tests passed. The i386 boot image and installer utilities compiled.
The full image generation, QEMU guest runs, e2fsck and physical tests were
NOT run because QEMU/e2fsprogs are unavailable in the build environment.

The protocol assumes atomic 512-byte logical sector writes and working flush
barriers. Torn log headers or media/controller failure are not recoverable
by this simple log; CRC mismatches fail closed. Drives that lie about flushes
can still corrupt data. Recent uncommitted writes are rolled back, not saved.
Checkpointing is group-based, not a guarantee that each successful syscall
is individually durable. Long-running open unlinked files or concurrent
operations can delay checkpoints; log exhaustion blocks further writes and
requires reboot/recovery. Expect additional disk writes and latency. This is
experimental crash consistency, not certification for production or sensitive
data. Back up the system and run the raw-boot tests on expendable media before
trying physical power-cut tests. Continue using `sync` and `poweroff` normally.
