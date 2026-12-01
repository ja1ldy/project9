# Historical development notes

These notes describe older revisions and are not the current feature list.

Revision 7 adds batched storage transfers and formatting barriers, Tiny-X
startup diagnostics, `/etc/os-release`, and `vmstat`. It retains the i386
BIOS boot paths and the ext2 native journal format.

Revision 8 coalesces ext2 journal writes and makes SDK installation optional.
Revision 9 adds experimental Intel em0 raw Ethernet, ARP/ICMP diagnostics,
process group and signal mask interfaces, and boot-time stale X11 socket
cleanup. The native shell remains the default. External TCP/IP sockets,
Realtek Ethernet, virtual consoles, upstream curses, full oksh and XDM
are not yet supported. See ifconfig(1) and netping(1) for limitations.

Revision 10 adds an experimental kernel IPv4 and UDP path on em0,
with a bounded ARP cache, connected-subnet and default routes, ICMP
request/reply, DHCP configuration and an IPv4 UDP DNS resolver.
Run `dhclient em0`, `ifconfig`, `route -n`, `ping -c 3 10.0.2.2`,
then `host example.com` on QEMU user networking. For static setup use
`ifconfig em0 inet 10.0.2.15 netmask 255.255.255.0`,
`route add default 10.0.2.2`, and `ifconfig em0 dns 10.0.2.3`.
The example addresses apply to QEMU only. Configure real networks
with their own addresses. The configuration is not persistent and
DHCP lease renewal is manual. External TCP, IPv6, IP fragmentation,
multiple interfaces, arbitrary routes, DNS TCP fallback and Realtek
Ethernet remain unsupported. Host-side packet tests do not replace
QEMU or physical-network validation.

Revision 11 adds experimental outbound IPv4 TCP on em0. The existing
local stream and datagram socket paths remain available. TCP implements
active open, checksum validation, one outstanding data segment, bounded
retransmission, receive buffering, and FIN shutdown. It is not a full
BSD TCP port: external listen and accept, nonblocking connect, congestion
control, window scaling, zero window probes and secure initial sequence
number generation are not implemented. Use only for controlled diagnostic
connections, not sensitive traffic or public-facing services. Eight TCP
slots are shared with closing connections.

Run `dhclient em0`, `nc host port` or `httpget host /path port`. The HTTP
client prints the raw HTTP response, including headers; it does not support
TLS, redirects or file validation. Ping now sends a 56-byte payload.
`/etc/hosts` is consulted before DNS and `/etc/resolv.conf` provides a
fallback nameserver. To enable DHCP at boot set `/etc/net.conf` to `dhcp`
and reboot; the default is `manual`. Alternatively set it to
`static address netmask gateway nameserver`. The DHCP client retries and
renews at half the lease duration. Server-provided renewal timers and
address-conflict detection are not implemented. Realtek Ethernet, IPv6,
external TCP server sockets, TLS and SSH remain outstanding. Host tests
exercise packet handling but guest runtime verification is required.

Revision 12 adds ICMP traceroute, netstat interface and routing reports, a small HTTP-only
wget client, private boot network logging and native Xlib xlogo, xmessage
and xev clients. The xlogo client uses the original vendored Xmu logo
routine. TCP retransmission uses bounded exponential backoff. Explicit IPv4
TCP listeners and nc -l are experimental and opt in. The Realtek
Ethernet driver, full TCP congestion control and TLS are not implemented. The new X11 clients and networking changes need guest testing.

Revision 13 adds an anonymous passive FTP download client with EPSV and
PASV support. Data connections use the control peer address rather than
an address supplied by the server. FTP is unencrypted and does not
accept private credentials. The experimental TCP implementation validates
option lengths before modifying connection state, rejects inconsistent
SYN flags, handles overlapping retransmissions and respects the receive
window when consuming FIN. Secure initial sequence numbers, full TCP
congestion control and zero window probing are still outstanding. The
SDL3, OpenBSD libcurses, oksh and BearSSL ports are not integrated.
The SDK also provides clock_gettime and clock_getres for realtime and
monotonic clocks with the native 100 Hz tick resolution. The seconds
counter is independent of the existing 32-bit tick counter wrap. These
are prerequisites for future SDL and oksh ports, not the ports themselves.

Revision 14 builds the supplied BearSSL source as `libbearssl.a` and adds
`httpsget host [path [port [CA-bundle]]]`. It uses TLS 1.2 with ECDHE and
AEAD suites, authenticates the certificate chain, hostname and validity
period. Revision 14 initially required hardware randomness; revision 17
uses the kernel entropy interface instead. The default
`/etc/ssl/cert.pem` is the Mozilla root set distributed in Debian
ca-certificates 20250419, without host-local roots. Replace it with an
up-to-date trusted root bundle as necessary. TLS 1.3, HTTPS in wget and
secure TCP initial sequence generation are not implemented.

The supplied OpenBSD ncurses 6.4 source now builds as a separate narrow
character `libopenbsd-curses.a`, with compiled project9, xterm and vt100
terminfo records. Run `cursestest` in the console or xterm, use arrows to
move the marker, and press q. The SDK headers are in
`include/openbsd-curses` (select this include directory before the native
headers when compiling). The native `libcurses.a` remains the installer
and top library until the upstream port has passed guest tests. Wide
characters, extended color pairs, termcap database compilation and the
on-target tic tool remain unsupported. SDL, oksh and Realtek remain
outstanding. The FTP stall has not been resolved in this revision.

Revision 15 removes the p9term X11 client in favor of xterm. Native
console cursor movement and erase character operations match the
project9 terminal description, and framebuffer geometry is reported to
applications. The narrow OpenBSD library is now the SDK default
`libcurses.a` with standard headers; `libopenbsd-curses.a` remains a
compatibility name. The installer and top still use the private native
curses implementation. Wide characters remain unsupported. Descriptor
limits (`RLIMIT_NOFILE`), `F_DUPFD`, `F_DUPFD_CLOEXEC`, and additional
string interfaces extend the libc SDK. The complete NetBSD libc, oksh
and Realtek driver are not yet integrated.

Revision 16 adds an experimental polling RTL8168/8111 driver for selected
older MAC revisions (B, C, CP, D and E). It uses the supplied OpenBSD
re driver register and initialization information; this product includes
software developed by Bill Paul. The driver refuses unsupported PHY and
MAC revisions. Only one Ethernet interface is active at a time. Use
`ifconfig`, `dhclient re0` and `ping -c 3 8.8.8.8` on a supported Realtek
machine. Intel em0 remains supported. Real hardware testing is required.
The installer and top now link the narrow OpenBSD curses library, which
has replaced the former native compatibility library. Additional NetBSD
string, wide string, memory and search routines are available in libc.
The C locale remains the only supported locale; wide curses, full NetBSD
libc, full oksh and SDL remain unported. Preserve a known good image before bare metal testing.

Revision 17 adds a kernel ChaCha20 generator with SHA-256 entropy mixing,
key erasure and getentropy/arc4random interfaces. Timing samples from
interrupts, input, disks and network receive activity are mixed without
claiming an entropy estimate. Until a trusted seed is supplied, random
reads fail with EAGAIN. On an installed system, run `randomseed -i` as
root at the console and enter a fresh 32-byte seed as 64 hex digits from
a trusted external generator. Do not pass the secret on the command
line or reuse seeds across machines. `randomseed -H` explicitly opts
into trusting RDRAND, if available. BearSSL uses getentropy only.
Startup consumes /etc/random.seed, synchronizes the deletion, then
initializes the generator and writes a fresh seed through a private
temporary file and synchronized rename. Halt and reboot refresh it.
Seed files have mode 0600 and are not included in release images. They
are not encrypted at rest; this requires protected key storage or an
operator secret. Unlinking cannot securely erase journal or disk copies.
A crash during seed rotation may require fresh provisioning. Disk or VM
snapshots must not be rolled back or cloned with seeded state. RAM rescue
mode refuses trusted seed provisioning. This implementation has not been
independently audited or qualified as an entropy source.
