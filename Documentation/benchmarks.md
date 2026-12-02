# Development measurements

These are maintainer observations from November 2026 development builds,
not independently reproduced benchmarks. Results depend on the exact image,
network, disk and measurement method. The QEMU host is Debian on arm64 using
TCG; the physical test machine is a ThinkPad SL510. Exact CPU, disk model,
network/cache state and revision hash were not recorded for every measurement.

| Workload | Environment | Observed result |
| --- | --- | --- |
| Installed system at console | QEMU, 2 GiB configured RAM, 1 GiB kernel ceiling | 8 MiB reported used |
| Window Maker, two xterms with top and pfetch | QEMU development test | 36 MiB reported used |
| Window Maker, NetSurf displaying Unix on Wikipedia, xlogo, xeyes, xterm | ThinkPad SL510 | 84 MiB reported used |
| Wikipedia initial page | ThinkPad SL510 | 2.3 s |
| Full Unix Wikipedia article | ThinkPad SL510 | 9.9 s |
| Installation including SDK, 2 GiB layout | QEMU TCG | 99 s |
| Installation including SDK, 2 GiB layout | ThinkPad SL510 | 126 s |
| Earlier uptime without kernel panic | Maintainer report, earlier development build | 6 h |

Memory figures are Project9's reported allocator usage, not independently
measured RSS or total hardware usage. Installation figures are the installer's
reported disk phase, excluding initial archive checksum verification and boot.
Web timings are interactive observations and are not a controlled cold-cache
benchmark. Do not compare them directly with unrelated operating systems.

For new runs record `uname -a`, the source commit, QEMU options or physical
hardware, boot mode, `pfetch`, `free`, workload and page state. Keep installation
phase timings and the final offline filesystem check. Use multiple runs for
performance comparisons.

## Update 20 qualification baseline

The maintainer reported these direct-disk, two-CPU QEMU measurements for
commit `ac7f8941`, after native libc, hardening and SMP tests:

| Configured RAM | Used allocator memory | Free allocator memory |
| --- | ---: | ---: |
| 256 MiB (SMEP) | 5260 KiB | 256756 KiB |
| 32 MiB (no SMEP) | 4364 KiB | 28276 KiB |
| 10 MiB (no SMEP) | 4284 KiB | 5828 KiB |

The 10 MiB console test is not a minimum desktop or real i486 qualification.
The SL510 checklist was also reported successful. Record `stability perf`
output and `free` after the same workload in Update 21, with at least three
runs per configuration. To time the old kernel with the same benchmark,
build only the updated `stability` user binary against the old source ABI
in a separate disposable checkout and install it into the test image.
Do not mix production release sets. The timing resolution is 10 ms; zero
elapsed ticks means the measurement fell below resolution, not zero cost.
No disk or graphics throughput gain has been measured in Update 21.
