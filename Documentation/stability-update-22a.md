<!-- Project9 contributions are under ISC. See LICENSE for scope and upstream terms. -->

# Stability Update 22a: GM45 firmware scanout

AI-assisted first graphics increment against Update 21 (`e4d39180`),
reconstructed from the Update 21 source archive and ARM host hotfix.
The maintainer identified the SL510 graphics functions as 8086:2a42
at 00:02.0 and 8086:2a43 at 00:02.1. Only the primary function is used.

The driver validates a firmware-configured linear XRGB8888 scanout against
the existing VBE handoff. It does not change display modes. It checks the
PCI memory decode bit, 64-bit BAR type and high dword, alignment, aperture
size, address range, RAM exclusion and BAR overlap before mapping a 72 KiB
register window. The mapping uses existing supervisor-only MMIO during PCI
initialization, before the shared kernel mappings are sealed. It reads the
active display plane, pipe state, dimensions, stride, offset and programmed
and live surface addresses. Tiled, rotated, line-doubled, mismatched and
unsupported modes are rejected. A rejected probe retains the original VBE
backend. Bochs and VGA text paths do not probe GM45. No GPU control register,
PCI configuration register or GTT entry is written by this driver. The
existing framebuffer mapping and access permissions remain unchanged.

The FBIOGETMODE structure is unchanged; backend 3 identifies a verified GM45
firmware scanout and retains the BIOS version, mode and OEM string. The new
FBIOGETSCANOUT request (0x6603) returns three 32-bit unsigned fields: plane,
pipe and hardware frame count. It requires a readable framebuffer descriptor,
checks the output range and uses checked copyout. Other devices and other
framebuffer backends reject the request. No physical addresses or arbitrary
register access are exported. The existing libc FBIOGETMODE forwarding
omission is corrected. Tiny-X reports GM45 when verification succeeded;
rendering is still software-based. The `sysctl hw.display` diagnostic prints
the backend, geometry and stride, and GM45 plane, pipe and frame count.

## Qualification

Run `make check-gm45 check-fb-render check-kernel-hardening check-sandbox
check-xsession` on the build host, and build the release normally. On the
ThinkPad, inspect `dmesg`, run `sysctl hw.display` twice separated by a second,
and run `libctest`, `stability hardening`, `stability smp`, `startx` and
reboot. The frame count should advance on a verified active pipe. If the
backend remains VBE, retain the diagnostic output; do not treat that as
native GM45 qualification. Test QEMU's Bochs path separately. The `text`
boot command remains available for recovery. No actual GPU has been tested
in the development environment.

This is a firmware-handoff driver increment, not full native modesetting.
Panel timings, PLLs, power sequencing, EDID, hotplug, native resolution
changes, GTT allocation, hardware cursor and 2D/3D acceleration are not
implemented. The display remains at the firmware-selected geometry.

## Register references

- Intel, G45 Graphics Core PRM, 321391-001, sections 7.2.11, 7.2.12,
  7.2.29 and display register address map:
  https://cdrdv2-public.intel.com/691004/g45_vol_1a_core_updated.pdf
- Intel G45 Display Registers PRM:
  https://www.x.org/docs/intel/G45/Vol_3_G45_register.pdf
- Intel i915 register definitions, checked for Gen4 plane, pipe and frame
  counter offsets:
  https://codebrowser.dev/linux/linux/drivers/gpu/drm/i915/display/i9xx_plane_regs.h.html
  https://codebrowser.dev/linux/linux/drivers/gpu/drm/i915/display/intel_display_regs.h.html

The driver is Project9 code; only hardware register facts are used.
