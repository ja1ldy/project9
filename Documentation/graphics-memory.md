<!-- Project9 contributions are under ISC. See LICENSE for scope and upstream terms. -->
# GM45 graphics memory management

Update 22d adds an internal, boot-time Global Graphics Translation Table
(GGTT) manager. The GGTT translates GPU aperture page indices to physical
pages. The driver still renders in software; allocating graphics memory
is not GPU command submission or a general VRAM allocator.

## Boot and inspection

Select any normal boot menu entry. On the qualified SL510 configuration,
the new memory manager allocates the same 1366x768 scanout and guard as
Update 22c. Check:

```sh
dmesg | grep gm45
sysctl hw.display
sysctl hw.brightness
```

A successful boot includes `gm45: GGTT pinned scanout 1033 pages at ...
(including guard)` and the existing native scanout message. The index
is selected from the verified aperture, not a fixed physical address.
`hw.display` should report `gm45 1366x768 stride=5504`. On other hardware,
normal framebuffer selection is unchanged. Use `boot fb=vesa`,
`ram fb=vesa` or text recovery if needed; see [graphics](graphics.md).

## Internal interface

`drivers/graphics/intel/gm45-ggtt.c` and its private header manage up to
four objects per zero-initialized manager, with at most 1033 pages per
object. Four descriptors are available but only the scanout is allocated
in production. Each successful reservation gets a distinct nonzero handle;
a released handle is invalid even when its descriptor is reused. Handles
are local to their manager. No userspace API is added.

| Operation | Ownership and state |
| --- | --- |
| `gm45ggttinit` | Accept a validated MMIO PTE window once. |
| `gm45ggttreserve` | Find an aligned non-overlapping interval; claim it before changing any PTE. |
| `gm45ggttalloc` | Allocate and zero all backing pages; require space for the allocation plus an 8 MiB free-memory reserve. |
| `gm45ggttbind` | Check original PTEs again, flush CPU initialization, install and read back mappings. |
| `gm45ggttpin` | Mark a verified bound object non-reclaimable until reboot. |
| `gm45ggttrelease` | Restore a bound object's original entries, verify them, then free backing and invalidate its handle. |

The state progression is free -> reserved -> ready -> bound -> pinned.
Reserved, ready and bound objects may be released before publication,
provided the caller has stopped every consumer of a bound object. Pinned
objects cannot be released. A partial allocation frees its pages and
leaves the reservation intact for the caller to release or retry.
A partial failed bind restores the touched entries before allowing release.
Unexpected changes to a bound object's PTEs or a failed restoration cause
panic rather than reuse of potentially live physical memory.

## Firmware ownership and memory accounting

The GM45-specific attachment still validates PCI identity, host bridge,
GGC, BSM, TOLUD, MMIO bounds, original plane, EDID and panel geometry.
The manager does not infer ownership of arbitrary valid PTEs: its caller
supplies a qualified interval and either zero entries or an exact linear
stolen-memory mapping as the only permissible original contents. It
rejects overlap with its existing objects even when their entries are
still unchanged. The driver retains the existing fence, ring and display
checks; a verified linear takeover is restricted to the same 128 MiB
configuration as before, excludes the original surface and its guard,
and excludes the last aperture entry. No whole-aperture clear occurs.

The scanout requests 1032 pages for pixels and one backed guard page,
4132 KiB in total, exactly as in 22c. The manager's fixed descriptor arrays
replace the old single page-pointer array; they cost approximately 12 KiB
of additional i386 kernel BSS. Other objects consume no backing pages
until explicitly allocated. The physical allocator remains the owner of
ordinary RAM; stolen memory is not reclaimed into it.

## Concurrency and rollback limitations

The interface is private to the boot CPU, under the existing console
serialization, before user processes and supervisor page-table sealing.
It does not provide a runtime lock or permit access from other CPUs.
The caller must revalidate fences and engines before binding, restore the
old display state before releasing a failed modeset, and never use cached
direct-map aliases after binding. The existing uncached aperture mapping
and GTT write/readback sequence are retained. A failed CPU aperture map
can leave an unpublished supervisor alias; the production path attempts
native modesetting only once. Live scanout is permanently pinned. No
runtime unpin, DMA synchronization framework, late mapping, eviction,
per-process GPU address space, GPU command submission, cursor or
acceleration is implemented. Firmware asynchrony, cache behavior and FIFO
watermarks still require hardware qualification. Do not expose these
operations through an ioctl or generalize them to other GPUs without
addressing those constraints.

## Development and tests

`make check-gm45` runs the existing scanout, panel, brightness and native
transition harnesses and the new `tools/gm45-ggtt-test.c`. The new harness
checks alignment, invalid sizes, overlapping reservations, object limits,
stale handles, zero initialization, allocation failure, revalidation,
pinned object rejection and restoration of linear and zero PTEs. The
native harness exercises the SL510's exceptional final PTE, firmware
fences and failed display transitions. See [testing](testing.md) and
[Update 22d](stability-update-22d.md) for qualification.

Design references (no upstream code imported):
[NetBSD intel_ggtt.c](https://github.com/NetBSD/src/blob/trunk/sys/external/bsd/drm2/dist/drm/i915/gt/intel_ggtt.c)
and [OpenBSD intel_ggtt.c](https://github.com/openbsd/src/blob/master/sys/dev/pci/drm/i915/gt/intel_ggtt.c).
Their separation of range ownership, binding and unbinding informs this
smaller implementation; their full DRM initialization and runtime
synchronization are not ported.
