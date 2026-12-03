<!-- Project9 contributions are under ISC. See LICENSE for scope and upstream terms. -->
# Driver source map

Keep hardware-specific implementations under the corresponding subsystem;
PCI enumeration should dispatch to drivers, not contain their implementation.

| Directory | Responsibility | Main regression entry |
| --- | --- | --- |
| `pci/` | PCI discovery, configuration serialization and dispatch | `make check-gm45 check-random` |
| `graphics/intel/` | GM45 attachment, LVDS/EDID, brightness, boot-time GGTT ownership and display transaction | `make check-gm45` |
| `graphics/framebuffer/` | Bochs/VBE and software framebuffer console | `make check-fb-render check-boot-video` |
| `tty/` | Console, keyboard, serial UART, terminal state and device interfaces | `make check-console-escape` |
| `input/` | PS/2 input events | Guest `libctest input` |
| `usb/` | UHCI, OHCI, EHCI and USB mass storage | `make check-usb-storage` |
| `block/` | ATA, AHCI, disk routing | `make check-usb-storage` |
| `net/` | Intel/Realtek Ethernet, IPv4 and flow filter | `make check-ipv4 check-firewall` |
| `rtc/` | CMOS clock | `make check-clock` |
| `entropy/` | Trusted PCI virtio entropy source | `make check-random` |

The Makefile explicitly includes supported source directories. When adding
one, update the kernel source list, test references and this table. Shared
kernel/user headers remain in `include/`; keep private register definitions
near the driver. MMIO must be mapped before the supervisor table is sealed.
Retain fallback paths and verify device identity, address bounds, DMA
ownership and failure cleanup. Do not reorganize imported upstream sources.

See [hardware](../Documentation/hardware.md), [graphics](../Documentation/graphics.md),
[networking](../Documentation/networking.md), [design](../Documentation/design.md),
[layout](../Documentation/layout.md) and [STYLE.md](../STYLE.md).

See [graphics memory management](../Documentation/graphics-memory.md) for
the private GM45 allocation lifecycle and boot-time constraints.
