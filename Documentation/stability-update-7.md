<!-- Project9 contributions are under ISC. See LICENSE for scope and upstream terms. -->

# Stability Update 7

This AI-assisted increment is based on Update 6. It prepares the existing
filesystem resolver for later object-level authorization, and stages more
syscall records in checked kernel memory. No new syscall, ABI number,
filesystem format, installed file, or external dependency is introduced.

## Path resolution

Ext2 and the legacy filesystem now use the same resolver (`fs/namei.inc`).
The existing per-component execute permission checks, absolute and relative
symlink expansion, 16-hop limit, real-ID access checks and inode reference
ownership remain intact. The resolver enforces the existing SDK PATH_MAX of
512 bytes including the NUL. Each ext2 component is limited to 255 bytes;
legacy directory components are limited to 14 bytes rather than silently
matching a truncated name. The direct directory lookup entry points also
reject oversized names. Ext2 paths on the legacy kernel retain the ext2
component limit.

A followed symlink with an embedded NUL in its on-disk payload is rejected.
Empty targets, oversized expansions, allocation failures, short reads and
cycles fail without retaining inode references or temporary pages. A trailing
slash in the supplied path or final expanded target requires a directory.
A no-follow lookup with a trailing slash on a symlink is rejected rather
than interpreting it as the symlink inode. Directory creation/removal and
renaming directories with trailing slashes remain supported; file creation,
link destinations, unlink of nondirectories and rename of nondirectories
reject trailing slashes. This intentionally tightens previous permissive
behavior. Existing generic legacy path error conventions are unchanged.

This is not unveil. Resolver traversal still permits namespace changes
between components in ordinary lookups, and there is no per-object policy,
pinned directory ancestry or mutation authorization. Correct unveil requires
that design and explicit alias, link, mount and rename tests. No security
interface has been exposed for it.

## Checked copies

Select snapshots its input sets and timeout and copies the ready sets back
using checked copies. Poll validates the descriptor array before processing,
uses an eight-entry local snapshot for small requests and one temporary page
for larger arrays, and copies the results back only on normal completion.
Allocation, input-copy and output-copy failures, interruption and timeout
release the temporary page. Interrupted poll leaves the input record intact.
The existing 64-descriptor ABI, readiness semantics and error conventions
remain. This adds a bounded temporary allocation only when more than eight
poll entries are used; allocation failure returns ENOMEM.

Clock and timezone output, the previous signal mask returned by sigactionx,
and supplementary group inputs/outputs also use checked copies. The signal
mask is staged in kernel memory while the process-table lock is held.
Existing argument range validation remains; multiple independent output
buffers do not form a general transactional copy interface. Not all direct
user-pointer consumers have been migrated.

## Verification

- `make check-sandbox`: both resolver configurations (including malformed
  link payloads, length limits, no-follow behavior, allocation/read failure
  and reference cleanup), poll snapshot tests (inline and page storage,
  allocation/copy failure, interruption, descriptor bounds and cleanup),
  existing pledge, usercopy and signal-state tests.
- `make check-resource check-boot-root check-doas-policy check-ipv4
  check-usb-storage check-random check-native-journal check-ext2-buffer
  check-pksh check-pksh-tilde check-re check-fb-render`: passed in the
  development container.
- Native i386 ext2 and legacy filesystem kernel and BTX boot images built.
  Native `libctest` compiled and linked. The bootstrap mapping budget passed.
- `libctest pathhardening` exercises real file and directory operations,
  trailing slashes and symlink expansion. `libctest pollsnapshot` exercises
  larger poll arrays and a record crossing a page boundary. Both are also
  included in the full libc suite. Run on a disposable guest image.

QEMU, e2fsprogs and physical hardware were not available in the development
container. Native execution, release generation and physical ThinkPad
regression testing remain unverified. Kernel stack guards, stack canaries,
unveil, DNS-only pledge and terminal redraw improvements remain open. No
unverified security claim is made. Review the AI-assisted changes and retain
the previous hardware-tested release before installing.
