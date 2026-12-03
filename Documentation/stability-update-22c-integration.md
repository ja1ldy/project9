<!-- Project9 contributions are under ISC. See LICENSE for scope and upstream terms. -->
# Stability update 22c — integration

Base: the native GM45 source with the GTT reservation, layout, takeover,
range and overlay fixes applied. The SL510 user reported successful native
resolution, brightness, scrolling, X11, hardening, SMP and shutdown in RAM
rescue; the networking portion of libctest failed. This increment is not
itself physically qualified.

## Changes

- Disk, live disk and RAM rescue now request the existing GM45 native
  transition automatically when its device and scanout checks pass. Other
  devices retain the VBE/Bochs framebuffer or text fallback. `fb=vesa`
  disables the independent transition; `fb=gm45` remains accepted and
  `fb=native` retains the firmware-wide mode request. No native register
  sequence or GTT ownership check is changed.
- The network pledge fixture binds explicit loopback ports, avoiding
  entropy-dependent UDP autobind, and distinguishes send, receive and
  child exit failures. IPv4 lease expiry and configuration changes retain
  queued loopback datagrams but discard stale external traffic. External
  networking entropy requirements are unchanged. The reported hardware
  failure is consistent with these paths, not yet reproduced on the SL510.
- Graphics, framebuffer, USB, RTC and entropy sources are organized by
  subsystem. Build and host-test source paths follow the moves.
- Consolidate the duplicate host curses demo Python script into the
  stronger replay test. Preserve build, storage, recovery and independent
  regression tools. Add task-based documentation and update manual pages.
- Repair a missing clock-test mock and stabilize the synthetic GM45 host
  fixture by linking it without PIE. Neither changes guest clock or GPU code.

## Local verification

Successful host targets: `check-boot-video`, `check-boot-logging`,
`check-gm45`, `check-fb-render`, `check-ipv4`, `check-firewall`,
`check-random`, `check-clock`, `check-sandbox`, `check-kernel-hardening`,
`check-performance`, `check-usb-storage`, `check-netclient`,
`check-xsession`, `check-x11-cleanup`. The native GM45 fixture also passed
30 consecutive runs after the host-link change. Python replay script
syntax check passed; full curses replay was not run.

Fresh i386 EXT2 kernel/boot image and SDK libctest executable built with
GCC 14.2.0, as did the legacy filesystem kernel/boot image. Bootstrap
memory checks passed (EXT2: 1331 available, 508 required; legacy: 1326
available, 508 required). Uploaded cached dependency files referenced an
unavailable toolchain path, so fresh build profiles were used. Full
installation images, release generation and QEMU execution were not
available in the validation environment. No physical tests of this
increment were run. Keep the known-good image and do not merge into stable
until guest and hardware tests pass.

## Qualification

Build the SDK installation image and test Disk, Live disk and RAM rescue
using their numbered menu entries on the SL510. Check `hw.display`, panel
and brightness, X11 and console behavior. Confirm `boot fb=vesa`,
`ram fb=vesa` and text recovery. Test a non-GM45 machine or Bochs/QEMU for
unchanged fallback. In RAM rescue run `randomseed`, `libctest netpledge`,
full `libctest`, `stability hardening` and `stability smp`. Record physical
NIC, DHCP and external networking separately from local socket tests.
See [graphics](graphics.md), [networking](networking.md) and
[testing](testing.md) for details.
