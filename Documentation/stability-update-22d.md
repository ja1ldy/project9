<!-- Project9 contributions are under ISC. See LICENSE for scope and upstream terms. -->
# Stability Update 22d: boot-time GM45 graphics memory management

AI-assisted increment against the Update 22c hardware-qualified source
(the maintainer reported commit `cf14a77`). The development baseline was
reconstructed from the supplied source archive plus the GTT v2, layout,
takeover, range, overlay and integration patches in order. The original
Git commit object was not available in this environment.

## Changes

The old native scanout path kept one static array of backing pages and
performed range selection, allocation, PTE writes and rollback inline.
This update introduces a private, bounded GGTT manager, with explicit
reservation, backing, binding, pinning and release. Its only production
consumer is the existing 1366x768 scanout. It accepts multiple reservations
in the boot-time interface, but never treats arbitrary valid firmware PTEs
as free. The current qualified firmware handoff and display sequence are
preserved. No new ABI, driver dependency, Python tool, hardware cursor or
runtime GPU allocation interface is introduced.

See [graphics memory](graphics-memory.md) for ownership and state rules,
[graphics](graphics.md) for boot and recovery, and [testing](testing.md)
for guest qualification. The two previously noted release dependency
issues are outside the scope of this increment.

## Verification performed

Host GCC 14.2.0 (Debian), existing i486 target baseline:

- `make check-gm45 check-boot-video check-boot-logging check-fb-render
  check-kernel-hardening check-sandbox check-performance check-xsession
  check-x11-cleanup`: all passed.
- GGTT and native transition host harnesses with undefined-behavior
  sanitizer and nonrecovering errors: passed.
- `make -j8 ARCH=i386 PKSH=legacy build/i386/xv6.img`: passed.
- `make -j8 ARCH=i386 PKSH=legacy FILESYSTEM=xv6-fs
  build/i386/legacy/xv6-legacy.img`: passed.
- `python3 tools/boot-memory-test.py` and the same script with the legacy
  kernel path: passed. The EXT2 build has 1328 bootstrap pages available,
  the legacy build 1322; each needs 508 pages for maximum mappings.

These are synthetic and build results. Real MMIO write/readback failure,
firmware asynchrony and cache/translation behavior have not been exercised
on hardware for this increment. QEMU execution, complete installation
image generation and release generation were not performed locally.

## Required qualification

Build with `make -j4 ARCH=i386 PKSH=legacy SDK_TEST=1` and test on disposable
media. Keep a known-good 22c image. Check Disk, Live disk and RAM rescue
menu entries on the SL510, `fb=vesa` recovery, non-GM45/QEMU fallback,
full `libctest`, `stability hardening`, `stability smp`, brightness,
console scrolling, X11 edges, exit and restart, and poweroff. In particular,
verify `hw.display` and the new `GGTT pinned scanout` message. The selected
index may differ; no other object should be allocated at boot. Generate
and verify the release only after these tests. Do not merge into stable
solely on the basis of the host results.

Further work: synchronized runtime mapping and GPU ownership transitions,
hardware cursor allocation and display programming, then acceleration.
