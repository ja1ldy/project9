<!-- Project9 contributions are under ISC. See LICENSE for scope and upstream terms. -->

# Stability update 15 — RockFS redundancy and rescue

AI-assisted implementation and testing; apply to stability update 14.
RockFS v2's original converted image passed user-supplied QEMU persistence
and offline checks. This increment adds a feature bit for a redundant
primary header in the previously unused final journal sector. New v2
formats enable it; the older v1/v2 formats remain supported unchanged.
The journal commits and replays the redundant header before clearing the
record count. Invalid idle header pairs fail closed. The host repair-header
command accepts only one valid matching copy on an idle journal and publishes
a separate image only after metadata and structural checking. Native fsck
and boot publication check redundant headers. No repair touches the source.

The loader supports `ro` for an initialized clean ext2/RockFS root. The
filesystem and root disk reject writes, pending journal replay is refused,
init skips services and persistent seed use, and console I/O/login remain
available when the console device and account already exist. The legacy
xv6 root kernel refuses `ro`. `data=noexec` controls secondary direct
pathname exec; installer target exec is always denied. Non-root mounts
reject device inodes and statvfs reports nodev/noexec as applicable.
The root remains executable. Non-PAE hardware still cannot enforce NX;
noexec is not an execution sandbox for arbitrary readable bytes.

Directory lookup now validates names of encountered allocated entries, and
indirect mapping refuses cycles along an individual pointer traversal.
CRC coverage is unchanged for directory blocks, indirect blocks, inode
extension bytes and regular file contents. A fault stops filesystem writes;
invalid root metadata fails mount. Do not reseal bad CRCs to hide damage.

## Verification

The selected host tests cover actual native journal code, simulated cached
and write-through disks, 802 existing buffered crash boundaries, 146 v2
metadata crash boundaries, 62 redundant-header transaction/replay crash
boundaries, and 54 ordinary journal crash boundaries. The v2 mount fixture
checks a clean read-only attach, statvfs, rejected writes/allocation/truncate,
zero physical write/flush count and pending transaction refusal. Boot parser
and disk authorization tests cover the new options and mount restrictions.
Six Python tests cover header repair, ambiguity, other metadata damage,
pending journal refusal, creation and copy-only recovery; external e2fsck is
mocked. Native formatter/checker tests use sparse regular-file adapters with
one/three-group v2, older v1/v2, 1/2/4 KiB blocks and 128/256-byte inodes.
The independent ext2 library checks ran successfully. Installer command
order and security/regression checks were also run. Both native kernel/BTX
builds and init/login/mkfs.rfs/fsck.rfs/rfsinfo linked; bootstrap budgets
1212 (ext2/RockFS) and 1207 (legacy) free pages versus 508 required.

No QEMU or e2fsck executable was available in the development environment.
The native guest paths, external e2fsck checking of actual new images and
complete release build remain to be verified by the user. Native installer
execution and physical storage qualification remain outstanding. Keep ext2
as the default, and use disposable images. General filesystem repair,
independent directory/indirect/data CRCs and larger offsets remain pending;
this is not a claim of production readiness or complete RockFS coverage.

## Native qualification

Apply over update 14; rebuild clean, generate release and create a new v2
image from the updated SDK test disk. Older boot kernels cannot read v2
with the new feature bit. Run the normal regression suite and check after
poweroff. Reboot an initialized persistent disposable image at the loader
with `boot ro`; verify `rfsinfo`, read existing data, deny file creation,
then power off and compare whole-image hashes from before/after read-only
boot. Test offline header repair on a damaged *copy*, not a real disk.
Use ordinary boot or copy-only recovery before `ro` if the journal is
pending. See Documentation/rockfs.md for details and limitations.
