<!-- Project9 contributions are under ISC. See LICENSE for scope and upstream terms. -->

# Stability Update 22c: 1366x768 framebuffer support

> Historical firmware-mode increment. For current automatic graphics selection and recovery, see [graphics](graphics.md).

AI-assisted increment against Update 22b plus the combination-mode brightness
hotfix. The maintainer reported an active GM45 plane B/pipe B, valid EDID
with preferred 1366x768, active LVDS timing of 1366x768, and successful
combination-mode brightness adjustment. The source framebuffer was 1024x768.

## Scope

This is firmware-assisted native-resolution support, not an independent
GM45 modesetting implementation. The BIOS must expose a suitable 1366x768
linear XRGB8888 mode. The loader does not synthesize timings or modify the
VBIOS, GTT, PLL, panel fitter, LVDS power or PWM registers. The Intel G45
PRM volume 3 sections 2.2.1, 2.2.2 and 2.3.2 describe the sequencing
requirements for changing the pipe source and panel fitter. Expanding the
firmware framebuffer by assuming adjacent aperture pages are owned by the
kernel would be unsafe. Independent modesetting requires verified graphics
memory ownership, panel/pipe transitions and recovery on real hardware.

## Loader and framebuffer

Escape at the boot menu, then enter `boot fb=native` (or `ram fb=native`
for RAM rescue). `BOOT_FB_NATIVE` is flag bit 4 in the existing bootopts
handoff. Its structure and magic are unchanged. Duplicate options and
text boot conflicts are rejected. Normal menu boots retain the original
1024x768 limit; the option is not persistent. The loader enumerates at most
256 advertised VBE modes, validates 32-bit direct-color linear format,
dimensions, byte stride, physical range and page alignment, and requests
an exact 1366x768 mode only when enabled. Wide mode stride must be at
least 5464 bytes, at most 8192 bytes and a multiple of 64. It is typically
5504 bytes but depends on firmware. The chosen mode is read back with VBE
4F03 and its mode information queried again before publishing geometry.
If absent or rejected, the best existing legacy mode is selected; if no
mode can be set, the loader requests text mode. Serial diagnostics
distinguish absent and rejected wide modes. No new modes are guessed.

The kernel accepts wide geometry only for a valid opt-in handoff, and
keeps Bochs at its original 1024x768 mode. GM45 independently checks the
active source, plane, pipe, surface and stride. On a valid wide scanout
with powered LVDS, valid EDID and matching preferred/active panel geometry,
it logs `gm45: framebuffer matches native LVDS panel 1366x768`. This is
geometry verification, not a measurement of display quality or refresh
rate. No change to the existing VBE fallback policy on attachment failure.

Console cell arrays and scanline buffer cover 113 columns by 32 rows;
old modes use their original viewport. The 1366-wide mode with 5504-byte
stride maps 4227072 bytes (4.03 MiB), including row padding. Existing
framebuffer mapping protections and device permissions remain unchanged.
The framebuffer region fits within both reserved virtual windows; the
largest accepted stride uses 6 MiB. No ABI structure change or new ioctl.
Tiny-X already consumes the runtime geometry and stride and allocates its
shadow buffer accordingly. Rendering remains software based. The wider
console arrays require a small fixed BSS increase even on legacy modes.

## Qualification

Development environment: synthetic BIOS selection/readback/fallback and
geometry tests, boot option validation, boot-root tests, GM45 scanout and
panel/brightness tests, framebuffer renderer tests (native and portable),
kernel hardening, sandbox, X11 session and socket cleanup tests, i386 ext2
and legacy boot-image builds and bootstrap memory checks. The ext2 kernel
BSS grew by 20480 bytes (20 KiB) compared with the rebuilt 22b hotfix.
Bootstrap pages available/needed: ext2 1334/508, legacy 1329/508.
The extra `check-x11-console` target fails to compile its stale extracted
`inodeaccess` fixture (missing `inodeaccessid`); the same failure was
reproduced on the unchanged 22b hotfix baseline. The fixture is not
changed in this increment. The complete
release, QEMU and physical wide mode are not executed here. The prior
combination hotfix was applied to the archived baseline, not independently
fetched from the remote repository.

On QEMU, check ordinary boot and `boot fb=native`; Bochs must continue to
report 1024x768. Run `libctest`, `stability hardening`, `stability smp`,
`startx` and exit. On the SL510, boot the new image normally first, then
reboot and use `boot fb=native`. Check `sysctl hw.display`,
`sysctl hw.panel`, `dmesg | grep gm45` and `sysctl hw.brightness`. If the
framebuffer remains 1024x768, the firmware-assisted request did not produce
a native mode. Record the serial loader diagnostics if available. Do not
claim the native-resolution hardware test passed in that case. If 1366x768
is reported, verify the rightmost console column, scrolling, X11 desktop
geometry, pointer travel to the right/bottom edges, window restoration,
brightness changes and restoration, X11 restart, RAM rescue and shutdown.
Recover with ordinary disk boot or `text` if graphics fail.

Reference: Intel G45 Graphics PRM 321394-001, volume 3, pages 27–31:
https://cdrdv2-public.intel.com/691013/g45_vol_3_register_0_0.pdf
