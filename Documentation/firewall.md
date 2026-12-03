# Native IPv4 flow filter

Update 18 introduces a small kernel filter inspired by PF, not a port of
OpenBSD PF. The filter is enabled at kernel initialization, before DHCP or
userspace startup. The default is to block new unsolicited inbound IPv4
flows and allow outbound flows. It applies to the existing native IPv4
transport stack, not raw Ethernet.

## Configuration

Root can inspect, enable, disable or replace the filter:

```sh
pfctl -s
pfctl -e
pfctl -d
pfctl -f /etc/pf.conf
```

`/etc/rc` loads `/etc/pf.conf` before network startup if the file exists.
A missing file retains the kernel's defaults; a malformed or unsafe file
stops that startup script without replacing the policy. The configuration
must be a regular root-owned file, not group/other writable, and cannot
be a final-component symbolic link. Maximum length is 4096 bytes.

Startup services run asynchronously with standard input detached from the
console and output appended to the private root-owned `/var/rc.log`.
If the log cannot be opened safely, init warns before login and discards
service output. DHCP renewal does not delay login. Use `pfctl -s` to
inspect the live policy; startup diagnostics are in the log.

Rules have this syntax, with an optional decimal destination port for TCP
or UDP. There are at most 32 rules. `#` starts a comment. Last match wins.
An empty ruleset restores the enabled defaults.

```
pass in tcp 8080
block out any
pass out udp 53
pass out tcp 443
pass out icmp
```

The above example permits new inbound TCP connections to 8080 and
restricts new outbound traffic to DNS over UDP, HTTPS over TCP and ICMP
probes. It does not automatically allow other services. DHCP and local
traffic are exempt as described below. Rules do not open sockets or
start services. Use a console when testing restrictive rules.

## Scope and state

- TCP uses its existing validated connection table. New active opens and
  new passive children require a matching policy decision. Established
  connections, pending admitted handshakes and their retransmissions retain
  authority after reload. Close them to remove that authority.
- UDP records successful outbound unicast transmissions, including the
  local and remote addresses and the remote port, on the originating
  socket. A matching inbound reply may pass for 30 seconds. There are
  eight entries per socket, at most 64 across the existing eight sockets.
  No live entry is evicted to permit a new flow: the send fails with
  `EAGAIN` when full. Expired state is reclaimed on the network tick.
  Explicit inbound rules allow otherwise unsolicited datagrams. Broadcast
  sends do not establish generic reply state.
- UDP state is cleared on policy replacement, socket reconnect or close,
  IPv4 reconfiguration and lease expiry. Reconfiguration or lease expiry
  drops non-loopback queued datagrams while retaining loopback datagrams.
  Already queued datagrams are not revoked by a policy change. A DHCP socket bound to privileged port 68
  can send to port 67 regardless of policy, and can accept replies from
  port 67 during the 30-second window following a successful send.
  The DHCP protocol itself must validate the transaction ID and fields.
- ICMP echo requests and outbound echo/traceroute probes are checked;
  corresponding replies are validated by the existing probe state.
- Local TCP, UDP and ICMP paths and Unix-domain sockets are not filtered.
  ARP and privileged raw Ethernet are outside the filter's scope. This is
  not an isolation boundary against root.

The policy and flow state are protected by the existing IPv4 lock. The
fixed-size ruleset and UDP state require no dynamic kernel allocation.
Counters count rule/default decisions and state capacity failures, not
all packets or bytes; state hits and DHCP bypasses are not counted as
rule decisions. Counters wrap at 32 bits. The ABI is version 1, syscall
130 (`PF_GET`/`PF_SET`), declared in `include/p9pf.h`. Only effective root
can use the syscall. Pledge and unveil do not grant it. The kernel copies
and validates a complete policy before changing it under the lock.

## Security limitations

This is not a general packet firewall. No per-address or interface rules,
NAT, routing, IPv6, VLAN support, rate-limited packet logging, or PF syntax
compatibility is provided. The filter cannot authenticate peer packets or
prevent an attacker on the local network from spoofing a valid tuple.
Existing connection limits still apply. Do not expose Project9 to an
untrusted network based on the filter alone. Independent review and
physical hardware qualification are pending.

New TCP connections, automatic UDP binds and external ICMP probes require
trusted kernel entropy. A missing seed results in `EAGAIN` (incoming TCP
SYNs are dropped until seeded). DHCP uses an explicit privileged port and
can bootstrap before trusted entropy; its transaction ID uses kernel
entropy when available, with the previous bootstrap fallback otherwise.

## Verification

`make check-firewall` exercises the actual kernel IPv4 implementation
with synthetic Ethernet frames, the rule parser, and the syscall boundary
with mock user-copy functions. It does not simulate every network or SMP
interleaving. Test native DHCP, DNS, outbound traffic and a local QEMU
forwarded TCP port with the filter enabled and an explicit permit rule.
