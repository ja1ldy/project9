<!-- Project9 contributions are under ISC. See LICENSE for scope and upstream terms. -->
# Networking

## Quick diagnosis

The native stack supports one active Intel em0 or experimental Realtek re0
Ethernet adapter at a time. Wireless networking and IPv6 are not provided
by this stack. Local sockets work independently of the physical interface.
The `ifconfig`, `route` and `netstat` status views work for ordinary users.
The other privileged diagnostics below should be run as root in a disposable guest:

```sh
ifconfig -a
netstat -i
netstat -rn
randomseed
pfctl -s
ping -c 2 127.0.0.1
libctest netpledge
```

`libctest` is present on the SDK test image. A passing network sandbox
subtest prints `NETWORK PLEDGE TESTS PASSED`. A successful loopback check
does not establish Ethernet link, DHCP, DNS or Internet connectivity.

## Read-only interface status

The existing `ip4config` syscall accepts `IP4_GET_EM` and `IP4_GET_RE` in
addition to `IP4_GET` and `IP4_SET`. The new operations return a checked
copy of the selected driver's existing `struct netinfo` (MAC address, link
state and frame counters); an absent adapter returns `ENODEV`. The libc
`p9_netinfo` wrapper accepts minor 0 (em0) or 1 (re0). No existing command
number, record layout or raw device permissions change. `inet` pledge
allows these read operations; `IP4_SET` and raw Ethernet remain restricted.
The host syscall tests exercise unprivileged reads, absent devices, invalid
buffers, pledge denial and root-only configuration. Rebuild the kernel and
userland together; new status utilities require these operations.

## Configure the active interface

The default `/etc/net.conf` is `manual`. For a persistent direct-root
system, set the first active line to `dhcp`, then reboot. The startup
service starts a background DHCP client and keeps renewing the lease.
Do not launch a second DHCP client. For manual testing of an interface
that is not already configured by a running DHCP client:

```sh
dhclient em0
ifconfig em0
netstat -rn
```

Substitute `re0` when that is the active interface. The static format in
`/etc/net.conf` is `static address netmask gateway nameserver`; use values
assigned to this machine and `0.0.0.0` for an absent gateway or nameserver.
See `man ifconfig`, `man dhclient`, `man route` and `man netstart`.
Do not use a guessed address on a real LAN. Inspect `/var/rc.log` and
`/var/netstart.log` for startup failures. RAM rescue changes are volatile.

After configuration, ping the reported gateway. Test DNS with `host` and
external TLS with `curltest` on a disposable system with trusted entropy.
The [flow filter](firewall.md) blocks unsolicited incoming flows by default.
Do not disable it to make local tests pass. Raw Ethernet tools require the
stack to release the interface; `netping` is not a substitute for `ping`.

## RAM rescue and entropy

The UDP test previously used an unbound source socket. The kernel's
random UDP port assignment returns `EAGAIN` without trusted entropy.
Bare-metal RAM rescue previously rejected all userspace seed injection.
It now rejects persistent seed input but allows fresh privileged input;
startup skips copied seed files and attempts Jitterentropy collection. The second test message,
`inet pledge child (Bad file descriptor)`, could report stale parent errno
instead of the actual child failure. The test now binds explicit loopback
source and destination ports, reports send/receive separately and reports
child status without stale errno. The TCP loopback path uses local streams.

Physical networking configuration can change asynchronously during DHCP
renewal. IPv4 reconfiguration and lease expiry now preserve already queued
loopback datagrams; stale non-loopback datagrams and firewall flow state
are still discarded. Incoming Ethernet packets with loopback source
addresses are rejected. The host tests include unseeded explicit-port
transfers and mixed queue preservation.

This does not turn an unseeded machine into a trusted Internet client.
Automatic UDP source ports, external TCP and TLS still require a trusted
seed. DHCP may bootstrap with its explicit privileged port. Use a trusted
legacy virtio RNG for a QEMU RAM rescue test; a physical system without a
fresh trusted entropy source may still lack external TCP/TLS in rescue.
Do not use a repeated seed or weaken entropy checks. See [entropy](entropy-tls.md).

## Source and regression map

- `drivers/net/em.c`, `re.c`: Ethernet hardware and bounded rings.
- `drivers/net/ip4.c`, `tcp.inc`, `pf.inc`: native IPv4, UDP, TCP and filter.
- `fs/local.c`, `fs/sysfile.c`: local streams and socket syscall/pledge dispatch.
- `usr/bin/net*.c`, `dhclient.c`, `ifconfig.c`: user configuration and diagnostics.
- `tools/ip4-test.c`: native stack with simulated interface and entropy.
- `usr/libc/tests/smoke.c`: guest syscall and network pledge tests.

```sh
make check-ipv4 check-firewall check-netclient check-random check-sandbox
```

Host tests are not a hardware qualification. Record boot mode, adapter,
link, address, entropy status and the first exact failing command when
reporting an issue. Do not publish credentials, entropy seeds or private
network details unnecessarily.
