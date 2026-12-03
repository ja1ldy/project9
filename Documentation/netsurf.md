# NetSurf and desktop performance

NetSurf 3.11 is no longer an installation set. Install the signed `netsurf` package as root when available in the repository, after configuring networking. It uses the base CA bundle and existing X11 server and fonts. The package installs `/usr/local/bin/netsurf`, resources under `/usr/local/share/netsurf`, and documentation and notices under `/usr/local/share/doc/netsurf`.

Start the desktop with `startx`. In its terminal, test the offline page first:

```sh
netsurf -f x file:///usr/local/share/netsurf/welcome.html
```

It should load without DNS, a network connection or an entropy seed. Test toolbar navigation and repeated redraws before testing online pages. For HTTPS, configure the interface with `dhclient em0` (or its actual name) and check `randomseed` first. Certificate checking remains enabled. JavaScript defaults to off for a lighter session; set `enable_javascript:1` in `/usr/local/share/netsurf/Choices` and restart to enable it. NetSurf is not a full modern browser engine.

## Implementation

The framebuffer scheduler uses monotonic deadlines and yields after at most 32 callbacks or a 10 ms budget (an individual callback may take longer). File fetching reads bounded chunks, returns to the event loop, and completes or reports errors including early EOF. Pending polls are not continually deferred by new requests. The local welcome page uses a local logo. X11 motion is coalesced in bounded batches, duplicate button transitions are ignored, and toolbar actions activate on release. Redraws are batched and the throbber stops scheduling when inactive.

Local stream sockets now have 32 KiB per direction instead of 2 KiB. Normal pipes retain the existing capacity. Tiny-X uses shadow rendering and damaged region presentation, larger transport queues, optimized full plane copies and fills, and runtime selected SSE or AVX copy routines where the kernel and CPU support them. Generic x86 paths remain available. The browser and X11 code are compiled with `-O2`. These changes do not implement GPU acceleration or MIT-SHM. The synchronous filesystem and individual browser callbacks may still introduce latency.

## Validation

On a host with a C compiler, X11 development libraries and Xvfb:

```sh
make check-netsurf-schedule check-nsfb-xlib
```

In the guest, outside X, run `stability desktop` and `tinyx --check`. Then run `startx`, open the offline page, test navigation, window movement, scrolling and online loading. Compare the same workload in RAM rescue and disk boot, and with hardware virtualization if available. Do not use a writable release master image for tests.

On an x86 Linux host with KVM enabled, the protected launcher supports:

```sh
python3 tools/qemu-safe.py --disk build/i386/install.img --accel kvm --cpu host
```

On other hosts keep TCG or use a supported acceleration backend. KVM accelerates the virtual CPU, not the guest X11 rendering algorithm. No runtime speedup is claimed until measured on a guest.

## Package build

From committed sources run `make ARCH=i386 PKSH=legacy netsurf-package`. The archive is `build/i386/packages/netsurf-3.11-i386.tar.gz`. Validate with `tools/pkg-publish-test.py` before signing and publishing. Native X11 and HTTPS startup need guest qualification.
