# Automatic entropy and TLS acceleration

The legacy PCI virtio entropy device is supported for disk, live disk
and RAM rescue boots. The same kernel-owned DMA buffers and validation
are used in all modes.
Attach a host-backed device to QEMU with:

```sh
-object rng-random,filename=/dev/urandom,id=p9rng \
-device virtio-rng-pci,rng=p9rng,disable-modern=on
```

The setup and safe QEMU launchers attach this device on hosts with `/dev/urandom`.
Use a trusted host and RNG backend. The kernel accepts a full 32-byte completion,
resets the device, disables bus mastering, mixes the seed into ChaCha20 and wipes
the DMA buffer. A malformed or timed-out request is not trusted. Modern-only PCI
virtio devices are not supported. Fresh boot entropy does not make restoring
snapshots of an already-running seeded VM safe.

On bare metal, startup uses the persistent seed and Jitterentropy paths on
persistent roots. RAM rescue skips persistent seed loading and saving entirely.
`randomseed -b` attempts fresh Jitterentropy collection if the kernel is not
already seeded. The existing physical timestamp-counter eligibility checks and
library startup and collection health tests remain mandatory. A failed collector
leaves the generator unseeded. Trusted virtio RNG still works in all boot modes.

The `randomctl` interface distinguishes persistent seed input (`RANDOM_SEED`,
still denied on RAM roots) from fresh root-supplied input (`RANDOM_FRESH_SEED`).
The latter is used by `jitterseed` and explicit hidden-console entry
(`randomseed -i`). The root-only `RANDOM_VOLATILE` query identifies RAM roots.
The kernel cannot verify the provenance of bytes supplied by privileged code;
this change trusts the boot image and privileged collector/operator, as on
persistent roots. Never feed a copied seed to the fresh-input operation.
Pledge restrictions on seed injection remain unchanged. RDRAND remains opt-in
(`randomseed -H`), including in RAM rescue. Timestamps and network events alone
are not credited as trusted initial entropy.

OpenSSL uses the upstream 32-bit x86 ELF assembly configuration, with runtime
CPU capability detection and portable fallbacks. The C code remains size-optimized
for the small live root. The build directory `browser/openssl-x86` isolates the
new configuration from old `no-asm` objects. Certificate and hostname verification,
trusted entropy requirements and TLS protocol configuration are unchanged.
The existing cURL multi-handle already shares connection and TLS session caches.

Local UDP with explicit source and destination ports and local stream
sockets work without initial entropy. The `libctest netpledge` fixture
uses explicit loopback ports so it exercises pledge even in unseeded RAM
rescue. Random UDP autobind, external TCP and TLS still require trusted
entropy. See [networking](networking.md) for diagnosis.

## Validation

On the host, run `make check-random` and `make check-jitterentropy`.
Boot a fresh guest with the entropy device, then run:

```sh
randomseed
randomseed -t
openssltest
dhclient em0
curltest -q https://en.wikipedia.org/wiki/Unix
```

The boot log should contain `random: seeded from virtio rng` and the generator
should report seeded before manual input. Compare the TLS phase (`tls` minus
`connect`) with the same URL, CPU model and machine configuration from the older
build. Repeat several times. Assembly acceleration on physical x86 CPUs and on
TCG may have different effects. Also boot without the device to verify the
existing fallback path. Keep a known-good disk image for bare-metal testing.

On the SL510, boot RAM rescue twice independently. Before running any manual
seed command, check `randomseed` and `randomseed -t`. The startup console should
report `random: software jitter seed accepted` and
`random: seeded for this RAM rescue boot` when collection succeeds. Check that
`/etc/random.seed` is not created or consumed by rescue startup or shutdown.
Test persistent Disk boot and a QEMU rescue boot with and without the trusted
virtio device. A QEMU guest advertising a hypervisor bit without virtio RNG
must remain unseeded until an explicit trusted source is provided.
Do not compare or publish raw seed bytes. The consecutive-read test is a
readiness check, not proof of entropy quality.
