<!-- Project9 contributions are under ISC. See LICENSE for scope and upstream terms. -->

# Stability Update 22c: experimental GM45 native scanout

AI-assisted increment against Update 22c. The maintainer confirmed that
`boot fb=native` retained 1024x768 despite valid EDID and 1366x768 active
LVDS timing. This increment adds an independent kernel mode switch for
that fixed panel, not a general-purpose modesetting or acceleration API.

> Historical implementation record. The subsequent [22c integration update](stability-update-22c-integration.md)
> makes the GM45 switch automatic on eligible systems. Use `fb=vesa` to
> skip it, or `text`/`textram` for VGA recovery. Earlier instructions below
> describe the explicit-request implementation, not current boot defaults.

## Boot and eligibility

At the loader prompt use `boot fb=gm45`. The loader starts the existing
legacy VBE mode; the kernel attempts its own switch after the high-memory
allocator is initialized, before sealing supervisor page tables and creating
userspace. `ram fb=gm45` is available for later rescue-mode qualification.
The flag is nonpersistent, conflicts with `fb=native` and text boot, and
has no effect on Bochs. Ordinary menu boots do not request the switch.

Only the existing verified 8086:2a42 attachment is eligible. The driver
requires 1024x768 linear XRGB8888 scanout, 4096-byte stride, stable powered
LVDS with matching 1366x768 active timing and valid preferred EDID, enabled
PWM, panel fitter on the active pipe, and no other enabled display plane,
pipe, cursor, sprite, VGA, external port, render ring or framebuffer
compression. Firmware register combinations outside the narrow supported
case are rejected. These checks are conservative; a usable machine can
still fail them.

## Scanout ownership and transition

Validate the GM45 host bridge and the graphics function, read the host
GGC and its graphics-function mirror, BSM and TOLUD, and check the
firmware-reserved GTT and data stolen-memory intervals. Only non-VT GTT
reservations of 1 or 2 MiB and documented mobile-chipset data sizes are
supported. The entire reservation must lie outside the physical allocator.
G4x does not require the legacy PGTBL_CTL enable bit; the control size
must still cover the CPU aperture and fit the reserved table. A nonzero
control base must agree with the derived GTT base. Existing firmware
surface PTEs must point into the data stolen-memory interval. Search for a 128 KiB-aligned run of zero GTT PTEs
beyond the existing surface, with no replacement of firmware entries.
Allocate and zero 1032 pages for 1366x768 XRGB8888 at stride 5504 plus one
backed guard page (4132 KiB total), retaining an 8 MiB free-memory reserve.
Map only the visible framebuffer span into a separate supervisor virtual
window. Flush cached initialization on the boot CPU before publishing the
uncached aperture; do not use the direct-map aliases afterward. Install
and read back the PTEs. On failure, clear and verify installed entries
before returning pages to the allocator. An unused supervisor aperture
mapping may remain on a failed attempt; it is not published to userspace.

The bounded boot transaction disables the PWM output, powers the panel off
using the existing sequencer, stops LVDS/plane/pipe and disables the PLL.
Change source geometry, stride and surface; disable the panel fitter.
Restart LVDS and the original PLL configuration, pipe, plane, panel power
and PWM. Verify live surface, running pipe, source, stride, panel power,
PWM period/duty and other saved control values. Timing registers, clock
dividers, panel delay registers and PCI LBPC are not reprogrammed. The
firmware's FIFO watermarks are retained; their adequacy is unqualified.
The original surface and its GTT entries remain intact. If the attempted
transition fails, restore the original mode before clearing new entries.
If restoration or GTT cleanup cannot be verified, halt with a panic rather
than return potentially live scanout pages to the allocator. Reboot without
the flag to recover. A successful allocation remains pinned until reboot.

The console changes geometry under its lock before userspace starts,
clears the new surface and updates the terminal viewport to 113x32 cells.
The existing framebuffer API exposes only the pixel mapping and runtime
geometry. No new control register mapping is exposed to userspace. Tiny-X
continues software rendering. No dynamic modesetting, general GTT manager,
GPU command submission, hardware cursor or acceleration is provided.

Implementation references: Intel G45 programming reference, volume 3
(display sequencing, panel fitter, LVDS, panel power and PLL registers),
volume 1 (graphics translation table and PTE format), and Linux i915 G4x
GTT size definitions. No upstream driver code is imported.

## Verification

Run locally: `make check-gm45 check-boot-video check-boot-logging
check-fb-render check-kernel-hardening check-sandbox check-xsession
check-x11-cleanup check-performance`. All passed, including mocked native
mode transition, occupied GTT rejection, allocation and mapping failures,
and failed live surface update with restoration and page reclamation.
Both ext2 and legacy i386 boot images rebuilt. `python3
 tools/boot-memory-test.py` passed (1332 available, 508 required pages).
These are synthetic tests and compilation, not hardware execution.
The older `check-x11-console` fixture failure documented in Update 22c
was not addressed. QEMU, e2fsck and full release generation were not
available locally. Physical GTT layout, panel power sequencing, actual
scanout and FIFO operation remain unverified. No changes were pushed.

## Hardware qualification

Use disposable USB media, not the internal disk. Build and test ordinary
boot first. QEMU should continue to report Bochs 1024x768 even with
`boot fb=gm45`. Run native libc, hardening, SMP and X11 tests. Then on the
SL510 try the opt-in command. Expect a brief panel blanking during the
transition. If the display does not recover, reboot using ordinary Disk
boot or `text` recovery. Serial diagnostics are useful if visible output
fails. Check `dmesg | grep gm45`, `sysctl hw.display`, `sysctl hw.panel`
and `sysctl hw.brightness`. Success requires a live 1366x768 framebuffer,
not just the EDID timing. Verify console and X11 edges, scrolling, frame
counter advancement, brightness control and restoration, X11 restart,
reboot and poweroff. Test RAM rescue separately only after direct boot
passes. If eligibility is rejected, report the exact diagnostic; do not
bypass the GTT ownership or panel checks. Keep stable unchanged.

## GTT reservation hotfix

AI-assisted follow-up to the maintainer's SL510 report
`gm45: native mode unavailable: unsupported or unreserved GTT`.
The previous test required PGTBL_CTL bit 0 and a nonzero table base,
which is not a reliable GM45 ownership test. The new path validates
the chipset reservation without writing GGC, BSM, TOLUD or PGTBL_CTL.
It records the raw values, allocator ceiling, and verified memory ranges
while the console lock is held, then prints after releasing that lock.
If no zero GTT run is found it logs the counts of zero and nonzero
invalid entries; neither occupied nor nonzero invalid entries are
replaced. The panel transition, backlight controls, ABI, boot default
and original-surface rollback are unchanged.

References used for register semantics (no upstream code imported):

- Intel Mobile 4 Series Express Chipset Family Datasheet, 320122,
  sections 4.2 and 19.1.14 (GGC).
- Intel G45 Graphics Core volume 1a, sections 7.2.24 and 7.2.27
  (GGC mirror and BSM).
- Linux `drivers/char/agp/intel-gtt.c`, G4x driver descriptor and
  `i965_gtt_total_entries` (legacy enable distinction and size encoding).
- Coreboot GM45 memory-map documentation (GTT reservation below data
  stolen memory).

Host verification with GCC 14.2.0, i386/i486 target: `make check-gm45`
passed, including a clear legacy enable bit, zero reported control base,
1 and 2 MiB reservations, malformed reservation, overlap, mismatched
mirror, out-of-range firmware PTEs, deferred diagnostics and existing
rollback cases. Native
host harness passed with undefined-behavior sanitization. Boot video,
boot logging, framebuffer rendering, kernel hardening, sandbox,
X session, X11 cleanup and performance targets exited successfully.
EXT2 and legacy kernel/boot images built; boot-memory test passed
(1331 available pages, 508 required). No full installation image,
release, QEMU or physical test was run in this environment. Physical
GTT control values are not yet known, so this is a candidate fix,
not a confirmed SL510 modeset. VT reservations, nonzero invalid
PTE reclamation and firmware-populated GTT takeover remain unsupported.

Rebuild on `current`, verify ordinary boot on disposable media, then
use `boot fb=gm45` at the loader prompt. Report all lines from
`dmesg | grep gm45` along with `sysctl hw.display`, `sysctl hw.panel`
and `sysctl hw.brightness`. If the switch is rejected or the display
does not recover, use ordinary boot or text recovery; do not bypass
reservation checks. Keep `stable` unchanged until guest and hardware
qualification.

## Firmware-populated aperture diagnostics

The SL510 reported GGC 0x380, matching mirror, BSM 0xb8000000,
TOLUD 0xc000 and PGTBL_CTL zero. Reservation validation succeeded,
but all 31999 entries following the firmware surface and its guard
were valid and nonzero. A valid PTE alone does not establish ownership
or show whether its backing is a scratch page or live firmware data.

When no zero run is available, report the surface page index, scanned
interval, first/middle/last raw PTEs, counts of linear stolen mappings,
other plain stolen mappings, and valid mappings outside stolen memory
or with unsupported flags. Also report the number of entries equal to
the first tail PTE and the longest identical-PTE run. These categories
are diagnostic, not permission to reuse entries. No additional GTT
writes, page allocation, mode transition or ownership change is made
on this failure path. Ordinary boot and the successful zero-run path
are unchanged. Correct literal backslash-n in deferred diagnostics.

AI-assisted change: `make check-gm45` and the native harness with
undefined-behavior sanitization passed, including the reported SL510
register values with a synthetic linear aperture, repeated mappings,
and mixed flags/addresses. Physical mapping contents remain unknown.
A general takeover of firmware mappings is not implemented. Do not
interpret the new classification as proof that a region is unused.

## Verified linear aperture takeover

AI-assisted candidate for the SL510 firmware-populated GTT report. The
reported PTE samples at indices 769 and 16768 match the linear mapping
from BSM. The truncated report does not establish that all PTEs match.
The reported TOLUD 0xc800 also conflicts with BSM 0xb8000000 and 128 MiB
of stolen memory; the reservation check still rejects that combination.
The matching TOLUD is 0xc000. No reservation check is relaxed.

Prefer the existing zero-entry allocator. If it fails, only the opt-in
native boot may attempt a takeover of a 128 MiB aperture exactly covering
the 128 MiB stolen-data region, with the original surface at offset zero.
Every PTE in the aperture must equal its consecutive stolen page address
with valid bit set and no other flags. Require disabled render and BSD
video rings with matching head and tail offsets, in addition to all
existing display and compression eligibility checks. Verify the complete
layout again before writes. Select the last fitting 128 KiB-aligned run
(31712 through 32744 inclusive), well beyond the original surface and its
guard. Remap only those entries to zeroed allocator pages via GTTMMADR;
never write the underlying firmware stolen pages. Restore the exact linear
PTEs on write or mode failure before freeing pages. Keep the panic-on-
unverified-rollback policy. Do not reclaim scratch, mixed or other valid
mappings. Ordinary boot and the zero-entry path remain unchanged.

Register references: Intel G45 PRM volume 1a sections 7.2.11 and 8.5
(GTTADDR and ring registers); Linux i915 engine MMIO base definitions
(BSD ring at 0x4000 for gen4). No upstream driver code is imported.
The boot path assumes firmware has relinquished graphics access; these
checks cannot establish the absence of asynchronous SMM access, nor
qualify hardware TLB behavior, panel sequencing or FIFO watermarks.
Use disposable media only; a reboot without fb=gm45 remains the recovery
path. No general graphics allocator or new user ABI is introduced.

Local verification: check-gm45, native host UBSan, boot video/logging,
framebuffer, hardening, sandbox, X session/cleanup and performance targets
passed. The synthetic 128 MiB layout test covers the reported PTE samples,
exact replacement span, rejection of mixed mappings, inconsistent TOLUD,
nonempty render and enabled video rings, allocation/map failures, changed
mapping before installation and mode rollback restoring every original
PTE. EXT2 and legacy kernel/boot images built; boot-memory test passed
(1331 available, 508 required). No complete install image, release, QEMU
execution or physical test was performed here. Keep stable unchanged.

## Range-scoped firmware GTT takeover

AI-assisted correction to the previous whole-aperture comparison. The
SL510 reports valid PTEs with two samples matching the stolen-memory
linear mapping, but the full-aperture test rejects the layout. The
transcribed report does not include the last PTE or complete counts,
so the exact mismatching entries are not established. The reported
TOLUD 0xc800 is still inconsistent with the accepted stolen range;
no chipset reservation validation is changed.

Reference implementations distinguish aperture size, GTT size, and
allocation ownership. OpenBSD `sys/dev/pci/agp_i810.c` (revision 1.99)
accounts for the separate G4x GTT reservation and excludes 4 KiB from
mapped stolen memory. NetBSD `sys/dev/pci/agp_i810.c` (revision 1.127)
checks bounds and stolen-memory ownership when binding pages. Both
BSD i915 GGTT implementations track ranges of allocated objects and
initialize the remaining space; a valid PTE by itself is not proof of
an allocation. These implementations initialize substantially more GPU
state than Project9; do not copy their unrestricted GGTT initialization
into the firmware-preserving boot path.

Retain the opt-in 128 MiB aperture/128 MiB stolen-memory configuration
and zero surface offset requirement. Search backward for an aligned
range of exactly reconstructible linear stolen PTEs, excluding the
original surface, its guard, and the final aperture page. Do not require
unrelated entries to be linear or modify them. A mismatch within a
candidate invalidates that candidate, rather than the entire aperture.
Reject malformed or intersecting active gen4 tiling fences; they affect
CPU aperture accesses even when the plane is linear. For takeover also
require both existing ring checks and a disabled overlay (read-only OCMD
at 0x30168). Recheck the selected PTEs, fence, engines and original mode
before installation. Retain exact PTE restoration on failure before
returning pages to the allocator. No new register writes, ABI changes or
external dependencies. Ordinary boot remains unchanged.

The 4 KiB accounting exception does not identify the exact last PTE
on this laptop. The entire final entry is left alone regardless of its
value. This range-scoped approach is still a firmware handoff, not an
implementation of BSD's full DRM/GEM ownership model; asynchronous
firmware use, hardware DMA/translation coherency and panel/FIFO timing
remain unqualified. Use disposable media, ordinary boot first, and keep
stable unchanged. No upstream code was imported. Sources consulted:

- https://github.com/openbsd/src/blob/master/sys/dev/pci/agp_i810.c
- https://github.com/NetBSD/src/blob/trunk/sys/dev/pci/agp_i810.c
- https://github.com/openbsd/src/blob/master/sys/dev/pci/drm/i915/gt/intel_ggtt.c
- https://github.com/NetBSD/src/blob/trunk/sys/external/bsd/drm2/dist/drm/i915/gt/intel_ggtt.c
- https://github.com/openbsd/src/blob/master/sys/dev/pci/drm/i915/gt/intel_ggtt_fencing.c
- https://github.com/openbsd/src/blob/master/sys/dev/pci/drm/i915/i915_reg.h
- Intel G45 PRM volume 1a, overlay register address table; i915
  intel_overlay.c, OCMD enable bit.

Local verification: GM45 host tests and UBSan passed. Tests exercise a
nonlinear final PTE, preserved noncandidate mappings, a mismatch in the
preferred range, an intersecting tiling fence, active overlay, fragmented
linear mappings, changed candidate PTEs before installation, failed
modeset rollback and existing reservation/ring/brightness checks.
Boot video/logging, framebuffer, kernel hardening, sandbox, X session,
X11 cleanup and performance targets passed. EXT2 and legacy kernel and
boot images built; bootstrap budget remains 1331 free pages, 508 needed.
Full installation images, release generation, QEMU and physical tests
were not performed locally.

## GM45 legacy overlay capability correction

AI-assisted follow-up for the SL510 report: GGC 0x380, BSM 0xb8000000,
TOLUD 0xc000, physical limit 0x7c000000, 31998 linear tail PTEs and
last PTE 0xffffffed. The range check and both ring checks have passed;
the rejection is the mandatory legacy OCMD debug-register probe. The
report does not distinguish a failed mapping from a register value with
bit zero set.

NetBSD i915_pci.c (revision 1.5, gm45_info) and OpenBSD
intel_display_device.c (gm45_desc) omit the legacy overlay capability
on GM45, unlike i965GM. The Intel G45 display PRM, section 3.2.8,
describes the on-chip overlay control readback as a debug path. Do not
map or depend on this debug page in the GM45-only native boot path.
Require the exact GM45 PCI ID explicitly. Retain all existing supported
sprite, cursor, primary plane, pipe, port, compression, ring, fence,
GTT reservation and PTE checks and rollback. No overlay writes or
upstream code import. No change to the boot default, brightness or ABI.

This removes the earlier overlay-idle prerequisite on GM45, rather
than proving that physical legacy overlay hardware is absent or idle.
BSD capability policy is not proof of firmware state. This experimental
firmware handoff continues to assume firmware no longer accesses the
GPU, including any undocumented or unsupported legacy overlay use.
Hardware coherency, FIFO watermarks and panel sequencing remain
unqualified; test on disposable media and recover with ordinary boot.
Do not merge to stable until physical qualification.

References:
- https://github.com/NetBSD/src/blob/trunk/sys/external/bsd/drm2/dist/drm/i915/i915_pci.c
- https://github.com/openbsd/src/blob/master/sys/dev/pci/drm/i915/display/intel_display_device.c
- https://cdrdv2-public.intel.com/691013/g45_vol_3_register_0_0.pdf

Local verification: check-gm45 and native harness UBSan passed, with
exact reported GTT layout, no access to the legacy overlay debug page,
non-GM45 rejection, enabled sprite rejection, and existing rollback,
ring, fence and brightness cases. Boot video/logging, framebuffer,
hardening, sandbox, X session/cleanup and performance targets passed.
EXT2 and legacy kernel/boot images built. Boot-memory test passed (1331
free pages, 508 required). Full installation images, release generation,
QEMU execution and physical modesetting were not tested locally.
