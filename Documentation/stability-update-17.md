<!-- Project9 contributions are under ISC. See LICENSE for scope and upstream terms. -->

# Stability update 17: native installer sets

Development target: `current`, based on update 16. This change does not promote
RockFS to the default filesystem or alter its on-disk format.

The release builder partitions the complete root manifest into the mandatory
base and ten independent optional application archives, plus the existing SDK
archive. The archive names and extraction order are fixed. The release and
live media checksum lists cover every archive and a new `sets.info` file
(`P9SETS1`, one name/block-budget/inode-count row per set). The installer
verifies all expected names before any target authorization, validates the
bounded metadata, and computes a conservative capacity budget with the same
RockFS geometry calculation as the formatter. A low estimate is not used to
bypass any filesystem allocation or archive validation. Checksums authenticate
nothing without trusted release provenance.

Five profiles select real archive subsets: minimal, desktop (default), server,
development and custom. Individual optional sets are editors, network, X11,
xterm, Window Maker, FVWM, browser, utilities, manuals, oksh and SDK. Custom
selection adds prerequisites and removes dependents when their prerequisites
are deselected. Required shell, login, account, entropy, storage and network
startup components remain in base. The existing oksh port is built as a separate
selectable executable; it is not a replacement or modernization of native PKSH.
License notices are retained even when their applications are omitted.

The installer supports full-disk, 2 GiB and bounded custom MiB MBR layouts,
manual/DHCP/static IPv4, secure account provisioning with opt-in doas, selected
set review and exact disk-specific erase confirmation. All layouts destroy the
old partition table. The installer still uses the existing kernel authorization,
archive extraction restrictions, journal, unmount, offline check and bootloader
publication order. Ordinary cancellation requests stop subsequent steps and
attempt to unmount and revoke authorization. Forced termination, disk failure
or power loss cannot guarantee cleanup. A failed install is not reported as a
bootable target. Boot code publication follows the successful offline check, with final synchronization afterward.

## Verification

The host suite passed 29 installer terminal cases, dependency closure for all
4096 masks, metadata parsing and capacity rejection, optional archive extraction
using the native pax implementation against fixture trees, and X session fallback.
All six allowed release symbolic links and unauthorized-link rejection passed.
The fixture release test uses real manifests and archive packaging; its disk
image backend is mocked and does not constitute a native installation.

The native i386 installer, newfs, mkfs.rfs and separate oksh executable linked.
Both ext2/RockFS and legacy kernel/BTX images built. Bootstrap memory checks,
RockFS, native journal, ext2 buffer, large storage, USB, boot root, reboot,
IPv4, doas, sandbox and resource checks passed. QEMU and e2fsprogs executables
are not available in the development environment; full release image generation,
installed guest operation, performance and physical qualification remain to be
performed by the maintainer. Independent ext2 library fixture checks did pass.

No upgrade wizard, partition preservation, multi-partition editing, runtime
package manager, GPT or UEFI is added. The release layout is changed: base.tar.gz
is now mandatory-only rather than the entire desktop. Use matched sets and
installer from the same build. Full integrity RockFS remains experimental.

Substantial AI assistance was used for this change; maintainer review and native
qualification are required under AI-POLICY.md.
