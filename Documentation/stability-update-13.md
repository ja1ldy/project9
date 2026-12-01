<!-- Project9 contributions are under ISC. See LICENSE for scope and upstream terms. -->

# Stability Update 13

This AI-assisted increment introduces the experimental RockFS v1 root format
on the existing ext2 engine. See [RockFS](rockfs.md) for the on-disk fields,
transaction rules, image creation commands and limitations.

The primary superblock signature, version and CRC are validated before
mount. RockFS requires the native undo journal; its mutable primary sector
is sealed when writing both dirty and clean state. Recovery validates the
original clean primary sector before replay. Group counts and free-counter
sums are checked at mount. Existing ext2 images retain their format and
behavior. The host image creator makes an explicit, separate copy, with a
read-only e2fsck check of the ext2 staging partition. The default build and
release still create ext2 images.

Run `make check-rockfs check-native-journal check-ext2-buffer check-boot-root`.
The RockFS variant exercises the real ext2 write/checkpoint path and journal
code with simulated power loss at 802 transaction boundaries and 54 journal
and replay boundaries. It also tests primary CRC and version rejection,
missing journal, non-root mount rejection, geometry and counter checks,
allocation, indirect blocks, zeroing and directory corruption handling.
Three Python tests exercise image creation and rejection paths using a
mocked e2fsck invocation. They do not validate an actual e2fsprogs image.

Both i386 ext2-engine and legacy kernel/BTX image builds and linked bootstrap
memory tests passed. Additional selected regression targets passed:
check-sandbox, check-resource, check-kstack, check-reboot, check-boot-logging,
check-signal-restart, check-exec-security, check-ipv4, check-usb-storage,
check-random, check-doas-policy, check-pksh, check-pksh-tilde, check-re and
check-fb-render. QEMU and e2fsprogs were unavailable in the development
environment. Full release creation, real filesystem creation and native
RockFS boot and persistence are still unverified.

The change does not add native mkfs/fsck, full metadata checksums, an
installer format option, a new VFS ABI, new installed filesystem paths or
new guest dependencies. Keep RockFS testing on disposable images.
