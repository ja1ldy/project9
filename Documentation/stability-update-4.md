<!-- Project9 contributions are under ISC. See LICENSE for scope and upstream terms. -->

# Stability Update 4

This increment is AI-assisted and starts with Stability Update 3 plus its
serial prompt and USB QMP test-harness hotfixes. It introduces separate
real, effective and saved credentials, strengthens the credential boundary
of doas and expands the existing non-PAE direct map. It preserves i386,
the i486 compiler baseline, BIOS/BTX, both filesystem backends and legacy
pksh. It does not introduce setuid executable mode bits or change the disk
format.

## Credentials

The process record retains `uid` and `gid` as effective IDs so existing
permission, device, account-management and network privilege checks remain
on the effective identity. It adds real and saved UID/GID fields. A new
process inherits all six IDs under the process-table lock. A successful
ordinary exec copies effective IDs into the saved IDs; a failed exec does
not change credentials. Login and doas establish a uniform identity.

The SDK now implements `getuid`, `geteuid`, `getgid`, `getegid`,
`getresuid`, `getresgid`, `setresuid`, `setresgid`, `seteuid`, `setegid`,
`setuid` and `setgid`. IDs are in 0..65535; `(uid_t)-1` and `(gid_t)-1`
mean unchanged only in the setres calls. The kernel validates every field
before applying a transition. Effective root may set arbitrary valid IDs;
unprivileged setres calls may select from the current real, effective and
saved IDs. The ordinary privileged setuid/setgid calls set all three
corresponding IDs; unprivileged calls can select the real or saved ID as
an effective ID. Temporary drops with a saved root UID remain reversible
by design. A permanent drop must also discard privileged groups and
inherited privileged descriptors as appropriate for the program.

The existing raw getuid/getgid syscall numbers still return effective IDs
for existing native binaries. The raw setuid/setgid calls keep their legacy
error convention and the legacy root-to-user primary GID fallback. New SDK
programs use new real-ID and POSIX setter syscall numbers; their setuid does
not implicitly change GID. Rebuild the SDK and applications together. The
new SDK needs an Update 4 kernel. Raw syscalls 117..125 provide the extended
credential interface. No old syscall numbers were reassigned.

File permission checks use effective credentials; access checks use real
UID/GID and supplementary groups, including during directory traversal.
A traversal failure still maps to ENOENT in the existing access ABI.
Signal authorization compares the sender's real/effective UID with the
target's real/saved UID, preserving the existing SIGCONT session rule and
init protection. Process quotas account by real UID; effective root is
required for access to the reserved process slots. The real root UID is
exempt from the per-UID quota, not from the global process ceiling.

Credential and supplementary-group changes clear the process argument
snapshot. Other processes must have matching uniform UID/GID sets and
supplementary groups to read argument snapshots; transitioned targets
remain private until ordinary exec of a uniform identity. Core dumps are
suppressed after credential changes and for mixed identities. A successful
ordinary exec with uniform IDs clears the transition flag. doas rejects
mixed real/effective/saved credentials, then retains its existing trusted
path, policy, password, fixed environment, descriptor and signal cleanup
requirements. Successful elevated exec resets all six IDs to zero, drops
supplementary groups and marks the process as transitioned. This is not a
complete doas security audit or a POSIX certification. The native id utility
shows real IDs when they differ from effective IDs.

## Memory and firmware

The direct map now reaches physical address 0x7c000000 (1984 MiB), ending
at virtual 0xfc000000, where the existing MMIO window starts. The user
address space, framebuffer and high MMIO mappings are unchanged. Byte
counts fit the existing signed 32-bit freemem/memlimit ABI. On a machine
with 2 GiB of contiguous usable RAM the kernel may use at most 1984 MiB.
On machines with less contiguous RAM, the BIOS range remains the limit.
Discontiguous RAM, high memory above this window and PAE are not supported.
No new CPU instruction requirement is introduced.

The E820 scanner examines the bounded map instead of returning on the first
usable record. Enabled reserved entries overlapping or following EXTMEM
cap the usable interval even if they occur later in the map. Zero-length,
disabled extended records and records above the 32-bit range are handled
without overflowing. Malformed mid-scan results, repeated continuation
values and overlong maps fail closed. A carry result after accepted records
terminates the map as permitted by older BIOSes; the legacy INT 15h/88h
fallback is used only if no E820 record was accepted. The loader still
requires at least 8 MiB and does not join adjacent usable regions.

Framebuffer and Ethernet BAR checks preserve the previous 1 GiB physical
MMIO floor on low-memory machines, and reject addresses below the actual
RAM limit on larger ones. General iomap rejects physical addresses inside
the direct RAM map. The static free-page bitmap grows by about 30 KiB.
Kernel page tables are still allocated per address space, so maximum-RAM
systems consume roughly 1 MiB more kernel page-table memory per process
than before. Low-RAM systems do not incur that per-process increase.

## Validation and limitations

Host targets executed successfully:

```
make check-resource check-boot-root check-re check-fb-render
make check-pksh check-pksh-tilde check-doas-policy check-ipv4
make check-usb-storage check-random check-native-journal check-ext2-buffer check-large-storage
python3 tools/boot-memory-test.py
python3 tools/storage-prompt-test.py
python3 tools/storage-usb-test.py
```

The credential host test covers authorized and denied ID transitions,
atomic rejection, restoration, permanent drops, signal authorization and
legacy behavior. The process-pool test checks quotas with split real and
effective UIDs. The E820 tests cover overlapping reserved records in both
orders, disabled records, overflow, malformed scans, repeated continuation
and older BIOS fallback. The linked bootstrap mapping test checks the
maximum page-table allocation budget. The ext2 and legacy kernel/BTX images
and native libc, libctest, login, doas, id, pksh and stability executables
compiled. No full release or guest runtime was tested in this environment.

Maintainer verification: build the SDK image with `make -j4 ARCH=i386
PKSH=legacy SDK_TEST=1`, then build the release. Boot a disposable SDK image
with 256 MiB and two CPUs; run `stability`, `stability hardening`,
`stability smp`, `libctest credentials`, `libctest nproc`,
`libctest inodepool` and `libctest`. Boot with 2048 MiB and verify the
1984 MiB ceiling and `pfetch`, `free`, `libctest credentials`, `libctest`
and clean shutdown. Repeat direct and RAM rescue modes; use virtio RNG in
both. Test login as an ordinary user and the authorized and denied doas
cases on a disposable image. Avoid exhausting a large TCG guest on a host
without sufficient available RAM. Run the USB harness after building the
release. Physical ThinkPad testing is still required.

Kernel stack guards/canaries, general user copy redesign, PAE/highmem,
pledge/unveil, NX/W^X, complete signals and job control, CPU mitigations,
RockFS and installer profiles remain separate work. No mitigation is
advertised by this increment.
