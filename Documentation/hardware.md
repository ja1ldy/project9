<!-- Project9 contributions are under ISC. See LICENSE for scope and upstream terms. -->

# Hardware support

Project9 boots through a 32-bit x86 BIOS using the BTX loader and a
supported ATA or AHCI disk. The loader queries the BIOS memory
map and uses the contiguous usable range containing the kernel, up to
the kernel's 1984 MiB direct-map ceiling. This boot path needs at least 8 MiB of
contiguous extended memory. The kernel discovers enabled processors
and legacy interrupt overrides from a validated ACPI MADT. It can
also use a firmware MP table. A machine with neither table uses the
8259 PIC and PIT on one processor. See the ACPI specification for the
[MADT and interrupt source overrides](https://uefi.org/specs/ACPI/6.4_A/05_ACPI_Software_Programming_Model.html).

The console uses a compatible VBE linear framebuffer selected by
firmware, the accelerated Bochs framebuffer, or VGA text mode. The
framebuffer interface reports the active geometry. The boot loader
looks for an 8-bit-per-channel XRGB mode within the console's bounds.
The initial firmware mode normally has a 1024x768 limit. The explicit `fb=native` loader option
allows a validated firmware-provided 1366x768 mode with a 64-byte-aligned
stride. It does not assume an unsupported BIOS mode or change GPU
page-table entries.

## Devices

| Node | Driver |
| --- | --- |
| `/dev/console` | Local VGA or framebuffer console and COM1 serial |
| `/dev/keyboard` | Raw i8042 keyboard events |
| `/dev/mouse` | Relative PS/2 auxiliary motion and buttons |
| `/dev/touchpad` | Relative PS/2 events from a detected Synaptics touchpad |
| `/dev/fb0` | Readable display pixels and framebuffer geometry |
| `/dev/rtc` | Read-only CMOS clock |
| `/dev/usb0` through `/dev/usb7` | Root-only raw USB storage reads |
| `/dev/null`, `/dev/zero` | Byte sink and zero-byte source |

The ThinkPad-oriented path targets firmware that exposes the keyboard
and pointing hardware through i8042. A compatible TrackPoint can
appear on the mouse stream. The touchpad driver identifies a
Synaptics PS/2 device and selects relative reporting. The event ABI is
available for a future display server and supports movement and three
buttons. Native ELAN and I²C-HID touchpads, absolute coordinates,
gestures, and a framebuffer write or mapping ABI require further work.

Init creates the device nodes on both fresh and existing disks. Input
and framebuffer devices are root-only. If the matching hardware is
absent, opening the mouse, touchpad or framebuffer node fails.
Run `man 5 dev` for the interfaces.

## Install

Boot a fresh image using the [release guide](release.md). To import a
previous disk, see the [ext2 migration guide](ext2.md#migrate-a-previous-installation).

The QEMU tests cover BIOS boot, ATA, AHCI, USB storage, and ACPI
shutdown. The maintainer reported all 30 Update 7 qualification checks
passing on a physical ThinkPad SL510, including direct USB and RAM rescue
boot, repeated USB hotplug, SMP and desktop operation. A later report found
that reboot shut the machine down instead of restarting it. Update 8 changes
the reset path; physical restart verification is still pending. The boot
path uses legacy BIOS.

## PCI storage and USB

Project9 enumerates PCI functions at startup. The storage driver uses
polled ATA on compatibility and native PCI IDE and polled DMA on AHCI SATA. The AHCI path
supports SATA disks with 512-byte logical sectors. It uses bounded
command waits and the filesystem flushes the drive at its durability
boundaries.

UHCI supports directly connected USB boot-protocol keyboards and
relative mice detected at startup. Keyboard input reaches the console
and raw keyboard queue. Mouse reports enter the pointer queue used
by `/dev/mouse`.

Native OHCI and EHCI drivers enumerate directly connected USB
Bulk-Only Transport disks with 512-byte logical sectors. OHCI handles
full-speed storage and EHCI handles high-speed storage. Init scans
for attachment and removal once a second. Run `sysctl hw.usb` to list
the active devices. Inactive minor slots are reusable. Each attachment
has a nonzero generation; an open file retains its original generation
across dup and fork. A read on a stale file fails even when the same minor
is assigned to another disk. The driver serializes scans, transport
and cache access under its storage sleep lock. A disconnect clears
the record and cached sector. A generation is never allowed to wrap.

An empty `hw.usb=` means no supported storage device is active. For a
bare-metal test, plug a flash drive directly into a port and keep the
`pci:` and `usb:` console messages. A host startup failure points to
the controller. A port probe failure names the stage the device reached.
An EHCI port routed to a companion controller may not be usable for
storage. UHCI mass storage is not supported. A successful probe on a
different port is sufficient for boot.

For root write failures, record the `disk:` backend and the `usb:` SCSI
opcode and sense key or the controller transfer status. Opcode `0x2a`
is WRITE(10) and `0x35` is SYNCHRONIZE CACHE. The driver allows up to
30 seconds per write or flush packet, clears recoverable endpoint stalls,
and does not suppress flush failures unless MODE SENSE explicitly
reports that the write cache is disabled. If the direct boot fails, use
RAM rescue with fresh media rather than repeatedly booting a possibly
unclean USB filesystem. An AHCI port with signature `0xeb140101` is an
ATAPI device, not a failed hard disk.

The raw USB file interface remains read-only and uses signed 32-bit byte
offsets. The matching Project9 boot partition can now be mounted as a
writable root with SCSI read write and cache flush commands. Arbitrary USB
partition mounts, hubs, xHCI, and OHCI/EHCI HID remain unsupported.
A separate supported USB disk connected at boot can be authorized as an
installation target; this path is experimental. The boot-discovered disk
identity includes the attachment generation, checked again under the
USB lock for each transfer and flush. Detaching and reconnecting a disk
invalidates the old installer authorization and root binding. Newly
attached USB disks are available for raw reads; installer discovery is
not refreshed until reboot. A removed USB root is not remounted
automatically. The active boot disk is protected. RAM rescue is available independently of native USB
storage. Direct USB root and the revised ATA/AHCI paths require guest and
physical validation before use with valuable data.

Run `python3 tools/storage-test.py --usb` to exercise both USB
controllers in QEMU with disposable read-only test disks, including
detachment and reattachment. The prebuilt release image is sufficient.

## Framebuffer console

The experimental GM45 firmware-scanout backend targets the primary
8086:2a42 controller on the ThinkPad SL510. It validates existing display
registers without changing timings or graphics memory mappings. Unsupported
states retain VBE. Run `sysctl hw.display` to identify the backend and read
the native frame counter when attached. See
[Update 22a](stability-update-22a.md) for scope and qualification.
On an active LVDS output, `sysctl hw.panel` reports the current panel timing
and EDID status. `sysctl hw.edid` prints the validated base block when
available. `sysctl hw.brightness` reports PWM duty; root may use
`sysctl hw.brightness=75` for direct PWM on a powered, stable panel.
Full-duty active-high combination PWM can be adjusted using the legacy
PCI brightness byte; other combination modes remain read-only. See
[Update 22b](stability-update-22b.md) for restrictions and testing.
For the SL510's reported 1366x768 LVDS panel, `boot fb=native` requests
that framebuffer geometry from firmware. GM45 compares the source,
stride and surface to the boot handoff and logs when its geometry also
matches the live panel timing and EDID preferred size. See
[Update 22c](stability-update-22c.md). Eligible GM45 systems now automatically attempt the experimental kernel-owned
GTT scanout and fixed-panel switch without a wide VBE mode. The maintainer
reported physical 1366x768 success on the SL510 in Disk and RAM rescue
with the preceding explicit-request driver. The new automatic default and
other configurations remain to be qualified. Use `fb=vesa` to skip the
switch. See [graphics](graphics.md) and [native modesetting](stability-update-22c-native.md).

Without hardware scrolling, the console keeps characters and colors
in RAM. It renders changed viewports from those cells after scrolling.
The text console does not need to read pixels back from video memory
on this path. Graphics clients still access the hardware framebuffer.

The poweroff path uses a basic ACPI FADT and static S5 package when
available. It also supports emulator power control. Firmware that
requires an AML interpreter or hardware-reduced ACPI is outside this
path. See [Update 8](stability-update-8.md) for the separate reboot path,
its fallback order and verification limits.
