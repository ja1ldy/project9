# Stability update 3: USB lifetime, entropy and signals

This update was developed with substantial AI assistance against Update 2
plus its errno hotfix. The maintainer reported successful Update 2 guest
boot, SMP, hardening, process quota, 288-file and complete libc tests. Those
results qualify the baseline, not Update 3. Keep a known-good image.

## USB lifetime and security

The eight USB storage slots are reused after disconnect, without changing
node numbers or the on-disk format. Each slot starts with generation zero
and receives a nonzero generation on each successful enumeration. A slot
is retired if its generation reaches UINT_MAX and the device detaches;
wraparound cannot turn an old handle into a valid new handle. Failed probe
attempts do not consume generations. A port denied a slot is retried on
subsequent scans. Failed devices remain unavailable until a port change.

The USB storage sleep lock protects slot selection, attachment identity,
controller operations, cache identity and disconnect cleanup. It serializes
scanning against synchronous I/O. Disconnect invalidates the cache and
clears device state, including SCSI tags, endpoints and write-through
state. A controller's DMA state remains allocated for its lifetime. The
host drivers retain their existing bounded transfer and reset procedures.
The generation is checked while holding the lock, before and after a
successful transfer or flush; raw cache hits also check the live identity.
No old file descriptor can be rebound by minor-number reuse. A raw open
captures the generation while the inode is locked; dup and fork share the
open-file description. Raw reads are still root-only and read-only.

The block layer captures USB generation alongside boot-discovered disk
geometry. All USB block transfers and flushes use that generation. The
installer rejects stale discovery or authorization even when a replacement
has identical capacity and partition bytes. Discovery remains a boot-time
snapshot: hotplug supports raw reads, not new installer targets or new root
mounts until reboot. Detaching a mounted USB root remains an I/O failure,
not an unmount/recovery mechanism; the existing filesystem fault handling
applies. Do not unplug active root or installer media. This update does
not claim to repair the physical SL510 EHCI companion-routing issue.

## RAM rescue entropy

The legacy PCI virtio RNG probe no longer skips a validated RAM-root boot.
PCI enumeration occurs after the RAM-root reservation and page allocator
initialization. The statically aligned kernel DMA buffers, queue validation,
timeouts, reset, bus-master disable and buffer wipe are unchanged. Fresh
host-backed entropy is accepted only on successful completion. A trusted
host and RNG backend are required. Userspace seed injection into a copied
RAM root remains forbidden; its saved seed file is not persistent. Hardware
without an eligible trusted source retains the existing fail-closed behavior.

## Signals and shell

The native signal send interface returns explicit EINVAL, ESRCH and EPERM.
The legacy one-argument kill syscall still returns 0 or -1. The libc kill
wrapper uses EPERM for the explicit -1 permission result. Broadcast excludes
init and the sender. Target authorization retains the existing UID and
same-session SIGCONT rules. Handler masks clear out-of-range bits and
unmaskable signals. An interruptible wait no longer performs default stop
action on a caught stop signal deferred during another handler. The current
single saved signal context and unsupported SA_RESTART remain unchanged.
The SDK tests cover pending-mask reporting, sigsuspend restoration, errors,
permission denial and deferred stop delivery. Native execution is required.

Legacy pksh retains the original parser, evaluator, history and executable
identity. The word motion and deletion algorithms are adapted from the
supplied oksh 7.9 emacs.c x_bword/x_fword and deletion bindings. Escape-b/f
move by words; Escape-d kills forward; Escape-Backspace and Ctrl+W kill
backward. Ctrl+Y restores the bounded kill buffer. The editor remains ASCII
and single-line. This is incremental source integration, not a complete
oksh fork, Vi implementation or POSIX job-control overhaul.

## Validation

Host commands:

```
make check-usb-storage check-large-storage check-random check-jitterentropy
make check-resource check-pksh check-pksh-tilde
make check-native-journal check-ext2-buffer check-doas-policy check-ipv4 check-boot-root
```

The host USB test simulates 39 generations on one slot, stale raw/transfer/
flush handles, a cached sector invalidated by a port change, full slot
exhaustion and wrap prevention. The installer test rejects writes and
flushes through a stale selected USB target, rejects stale discovery and
allows revocation without authorizing replacement media. The root storage
fixture tests boot partition identification. The virtio RNG host test now
calls the public probe entry point as well as checking completions, reset,
invalid lengths and timeouts. The existing host regressions also pass.
Both ext2 and legacy i386 kernel/BTX images compile; native pksh, stability
and libctest compile. No full release or guest runtime is verified here.

On the maintainer's host build `make -j4 ARCH=i386 PKSH=legacy SDK_TEST=1`
and `make ARCH=i386 PKSH=legacy release`. Use disposable images. Boot the
SDK image in direct storage mode and run `stability`, `stability hardening`,
`stability smp`, `libctest nproc`, `libctest inodepool` and `libctest`.
Boot RAM rescue with the legacy virtio RNG device and check `randomseed`
and `randomseed -t`; repeat without the RNG to verify the existing fallback.
Run `python3 tools/storage-test.py --usb --serial` after building the release.
It tests OHCI and EHCI using disposable media, holds a duplicated descriptor
across replacement, checks that old reads fail, checks fresh reads, and
repeats detach/reattach ten more times per controller. Native QEMU and
physical ThinkPad tests have not been run in this environment. The native
USB and signal tests are added but not yet guest-qualified.
