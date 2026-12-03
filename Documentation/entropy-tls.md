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

On bare metal, the existing persistent seed and Jitterentropy paths are unchanged.
RDRAND remains opt-in; timestamps and network events are not credited as trusted
initial entropy. RAM rescue still rejects userspace seed injection, including
seed files copied into RAM, and does not persist changes to its root image.
The kernel can now accept fresh entropy from the trusted virtio device
in this mode. A seed file saved in a RAM root is not durable across boots.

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
