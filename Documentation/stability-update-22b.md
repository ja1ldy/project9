<!-- Project9 contributions are under ISC. See LICENSE for scope and upstream terms. -->

# Stability Update 22b: LVDS panel, EDID and backlight

AI-assisted increment against the Update 22a source archive. The maintainer
reported successful GM45 scanout attachment (plane B, pipe B) on the SL510
and an advancing frame counter. The full desktop/RAM rescue checklist for
22a was not complete at this point.

The verified GM45 scanout is retained. An enabled LVDS port assigned to
that pipe identifies an active internal display, not a general connector
inventory. The active timing comes from the pipe HTOTAL/VTOTAL registers;
it may differ from the framebuffer source dimensions due to panel scaling.
No timings, PLLs, panel power registers, panel fitter or GTT entries are
changed. EDID failure does not invalidate the scanout or the LVDS detection.

## EDID

After confirming the panel is powered and not sequencing, the driver maps
one additional supervisor MMIO page during PCI initialization, before
kernel mapping seal. The DDC operation uses GMBUS pin pair 3 (LVDS panel),
100 kHz, I2C address 0x50, index 0 and exactly 128 bytes. It runs once at
boot, acquires the GMBUS hardware semaphore by reading status, refuses
already-owned or active controllers, bounds each wait to 1000 iterations
with a 10 microsecond PIT delay, requests STOP, resets the controller on
transaction failure, restores the prior selector and releases the
semaphore. The EDID header, version 1.x (revision up to 4), digital input
and checksum are checked before caching. Preferred dimensions are reported
from the first detailed timing when the preferred-timing flag is set.
No extension blocks, GPIO bit-bang retry, VBT parsing, EDID override, DP AUX
or hotplug support. A checksum is an integrity check, not authentication.
The raw EDID can contain a display serial number; do not post it publicly
without review.

## Brightness

Only a verified active LVDS scanout with a powered, stable panel and enabled
PWM on the same pipe can be adjusted. PWM period must be nonzero and current
duty at most the period. Hardware phase-in is not writable. The combination
mode hotfix permits legacy brightness byte adjustment only with active-high,
full-duty PWM. Other combination configurations remain read-only. Active-low electrical polarity is
preserved; no firmware-specific inversion quirks are inferred. Percentage is
PWM active-time duty, not calibrated luminance. The requested range is 20 to
100 percent, rounded upward to a whole duty count. The current frequency,
polarity, enable state and power sequence are unchanged. In direct mode PCI
configuration is unchanged.
A kernel spinlock serializes panel snapshots and PWM writes. The register
is checked before writing and read back afterwards; an unexpected readback
attempts restoration only if the period is still unchanged. Firmware SMI
or hotkey activity is not serialized by the kernel lock. No brightness
writes occur at boot, and settings are not persisted across reboot.

The combination-mode hotfix uses only byte offset F4 in PCI function 00:02.0,
leaving the full-duty PWM register and the adjacent scratch bytes unchanged.
The reported percentage is the legacy control value on a 0–255 scale, not
measured luminance. The kernel checks the device identity and previous byte
under the PCI configuration lock, writes one byte and verifies readback.
Unexpected readback returns EIO without repeated writes. Firmware changes
are not serialized by this lock. Physical brightness response is not yet
verified. The firmware may retain a changed value across warm reboot.

## ABI

`FBIOGETPANEL` (0x6610) returns seven unsigned 32-bit words: flags, current
width and height, EDID preferred width and height (zero when unknown), PWM
duty and period. Flags are defined in `include/devices.h`. The hotfix adds
`FB_PANEL_LBPC`, with bits 15:8 containing the legacy brightness byte when
that flag is set. The structure size and request numbers are unchanged.
`FBIOGETEDID` (0x6611) returns 128 bytes of validated cached EDID, or ENOTTY.
`FBIOSETBRIGHTNESS` (0x6612) consumes a single unsigned 32-bit percentage.
All requests require a readable `/dev/fb0` descriptor and checked user
memory. The setter additionally requires a writable descriptor and effective
root, denies pledge/unveil and rejects invalid values with EINVAL. Unsupported
modes and backends reject changes. The new requests deliberately avoid
0x6604, which is already assigned to FIONREAD. No raw MMIO or new syscalls.

## Qualification

Host: `make check-gm45 check-fb-render check-kernel-hardening check-sandbox
check-xsession`. Native: build and verify release checksums. QEMU should
retain Bochs and reject the panel/brightness commands; run `libctest` and
`startx`. On the SL510, run `dmesg | grep gm45`, `sysctl hw.display`,
`sysctl hw.panel`, `sysctl hw.brightness`. If direct PWM or writable
combination PWM is reported, record
the initial duty percentage and try a small change, then restore the
original value (rounded percentage). Do not test a zero/off level. Use the
loader `text` recovery mode or boot the 22a image if the display is unusable.
EDID and panel detection passed on the reported SL510 (1366x768 LVDS).
The maintainer subsequently reported that the combination-mode brightness
hotfix worked on the SL510; exact brightness readback values and the
full native security regression log have not been supplied.

## Register references

Intel G45 Graphics PRM 321394-001, volume 3, sections 2.4.5–2.4.11,
2.7, 2.8.2, 2.9.1 and 2.9.3 (especially pages 38–44 and 93–94):
https://cdrdv2-public.intel.com/691013/g45_vol_3_register_0_0.pdf

Intel G45 Graphics PRM 321391-001, volume 1a, section 7.2.44, page 187
(legacy backlight brightness byte and adjacent scratch bytes):
https://cdrdv2-public.intel.com/691004/g45_vol_1a_core_updated.pdf

Cross-checked with the Gen4 register definitions and transaction semantics:
https://codebrowser.dev/linux/linux/drivers/gpu/drm/i915/display/intel_gmbus_regs.h.html
https://codebrowser.dev/linux/linux/drivers/gpu/drm/i915/display/intel_gmbus.c.html
https://codebrowser.dev/linux/linux/drivers/gpu/drm/i915/display/intel_backlight_regs.h.html
https://codebrowser.dev/linux/linux/drivers/gpu/drm/i915/display/intel_backlight.c.html

Implementation is Project9 code using hardware register facts, not an i915 port.
