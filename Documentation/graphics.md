<!-- Project9 contributions are under ISC. See LICENSE for scope and upstream terms. -->
# Graphics and display recovery

## Choose a boot mode

Use any numbered menu entry: Disk, Live disk or RAM rescue. The loader first
sets up legacy VBE. The kernel attaches a validated GM45 scanout when the
primary device is Intel 8086:2a42, then attempts the existing experimental
1366x768 mode switch if all its prerequisites pass. A brief blank screen
and a change in console width are expected on successful transitions.
Other GPUs keep the existing VBE or Bochs framebuffer, or VGA text when
no compatible framebuffer is available. No Intel register programming is
performed on an unsupported GPU.

| Loader command | Effect |
| --- | --- |
| `boot`, `live`, `ram` | Automatic selection, matching menu defaults |
| `boot fb=gm45` | Same native attempt, explicit compatibility option |
| `ram fb=vesa` | RAM rescue with original scanout |
| `boot fb=vesa` | Disk with original scanout |
| `live fb=vesa` | Direct live disk with original scanout |
| `boot fb=native` | Request exact firmware-wide mode instead of kernel switch |
| `text`, `textram` | VGA text only; no graphical desktop |

`fb=vesa` disables independent native modesetting, not read-only GM45
firmware scanout attachment or supported backlight control. On QEMU it
retains Bochs. Options are not persistent. Do not remove the disposable
USB during a direct root boot.

## Inspect and test

```sh
sysctl hw.display
sysctl hw.panel
sysctl hw.edid
sysctl hw.brightness
dmesg | grep gm45
```

On the qualified SL510 configuration the expected native framebuffer is
1366x768 XRGB8888, 5504 bytes per scanline. The EDID preferred timing alone
is not proof that the framebuffer changed. Inspect `hw.display` and TinyX
startup. Run `startx`, check all edges and console scrolling, and exit.
Root can use `sysctl hw.brightness=75` with the supported powered PWM
configuration. Record and restore the original brightness. Other PWM modes
remain read-only. See [hardware](hardware.md) for supported devices.

## Driver design and limits

`drivers/graphics/intel/gm45.c` checks PCI identity and resources, live
plane and pipe, LVDS timing, EDID, PWM, GTT reservations and scanout
ownership. `gm45-ggtt.c` owns boot-time graphics allocations and
`gm45-mode.c` implements the bounded display transaction and verification. `drivers/graphics/framebuffer/fb.c` publishes the runtime
geometry to the console and framebuffer ABI. TinyX uses CPU rendering.
The driver retains the existing clocks, panel timings and original
firmware surface; native pages remain pinned until reboot. Native switching
is limited to verified single-pipe LVDS configurations. The [GGTT memory manager](graphics-memory.md) supports bounded boot-time
reservations, backing allocation and rollback. No runtime allocation,
runtime modesetting, hardware cursor or GPU acceleration exists.

Firmware-populated GTT ranges are handled by the previous range patch;
unknown mappings, active rings, overlapping fences and unsupported states
remain rejected. The GM45 legacy overlay probe was removed in the previous
hardware-qualified revision, but asynchronous firmware access and FIFO
watermarks are still unqualified. Failed verification rolls back or halts
if safe restoration cannot be verified. A failed switch is not a reason
to disable other safety checks.

## Acceleration development gates

Keep the existing CPU framebuffer path as the default until the following
steps have hardware qualification on the SL510. Do not expose arbitrary GPU
registers or commands through the framebuffer descriptor.

1. Introduce runtime GGTT ownership, locking and DMA visibility rules without
   changing the live scanout or firmware reservations. Verify bounds,
   failed allocation, stale handles and unbind after consumer shutdown.
2. Add a bounded cursor object and verified cursor register transaction.
   Preserve the software cursor for unsupported modes and on errors; test
   clipping, movement, console restoration and session exit on real hardware.
3. Add kernel-owned blit submission for bounded rectangle fills and copies.
   Validate dimensions, pitch, overlap, address arithmetic and object lifetime.
   Use a finite completion deadline, verified reset or safe disable, and CPU
   fallback. Do not let X clients submit raw command buffers.
4. Integrate the verified operations into TinyX and measure damage updates,
   window dragging and text scrolling against the CPU path.
5. Treat 3D as a separate driver project: command validation, GPU address
   isolation, synchronization, reset recovery and a compatible rendering
   userspace implementation must precede exposing any general command ABI.

These are requirements, not implemented features. A successful host register
mock does not establish hardware correctness or isolation. QEMU Bochs tests
cannot validate GM45 DMA or engine behavior.

## Recovery and reports

If a blank screen persists, reboot, press Escape and use `boot fb=vesa`
(or `ram fb=vesa`). Use `text`/`textram` if the firmware framebuffer itself
is unusable. Keep an earlier known-good image. Capture the exact `gm45:`
lines and `hw.display` before proposing further changes. Include PCI ID,
boot mode and image revision. Do not assume hardware attachment proves
native resolution. See [the native implementation record](stability-update-22c-native.md),
[boot](boot.md), [TinyX](tinyx.md) and [testing](testing.md).
