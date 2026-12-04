# Security

Project9 is an experimental operating system. It has not received an
independent security audit. Do not use it to hold sensitive data or expose it
as an Internet-facing service. Use trusted release images and disposable test
storage. The desktop can run without root within the single local login
session. Raw input is enabled only during graphics mode; applications in
the same login session are trusted with console access. The native `doas` is
restricted to the physical foreground console and explicit command policies;
it is disabled for ordinary users by default. Its privilege boundary remains
experimental and has not received independent review. Separate real, effective
and saved IDs are implemented, but the kernel is not fully POSIX-compliant.
Opt-in `pledge` restrictions are experimental and retain authority over
previously opened descriptors and mappings; see [pledge](Documentation/pledge.md).
Process kernel stacks have unmapped adjacent guard pages; the bootstrap and
secondary CPU scheduler stacks do not. Overflow may cause a fatal double
fault or reset; a separate emergency fault stack is not implemented. See
[Update 9](Documentation/stability-update-9.md).

The experimental [IPv4 flow filter](Documentation/firewall.md) blocks new
unsolicited inbound flows by default. It is not a complete PF port, cannot
authenticate peer traffic and does not replace an external firewall or an
independent audit. Root-controlled raw Ethernet is outside its scope.
TCP and automatically assigned UDP ports need trusted entropy; DHCP can
bootstrap before entropy is ready.

Update 20 enables supervisor-mode execution prevention (SMEP) per CPU
when CPUID advertises it, rejects writable-executable ELF load segments,
and leaves ELF segment holes unmapped. Process inspection hides exact
virtual sizes from unrelated unprivileged callers. These changes do not
implement NX, full W^X, SMAP, KASLR or speculative-execution mitigations.
See [Update 20](Documentation/stability-update-20.md) for the limits.

Report a suspected vulnerability privately to a maintainer if possible. Do
not include passwords, private keys, entropy seeds or real user data in a
report. Include the source revision, affected component, reproduction steps,
and the observed impact. Coordinate disclosure of exploitable issues before
publishing detailed reproductions. No security response SLA is promised.

See [accounts](Documentation/accounts.md), [entropy](Documentation/entropy-tls.md)
and [filesystem recovery](NATIVE-RECOVERY.md) for specific limitations.

Package infrastructure verifies detached repository signatures using an
independently authenticated public key bundled in official root filesystems.
Stateful verification rejects older generations and same-generation index
changes using root-owned local state bound to the signing key. Installation
stages validated dependency-free payloads, rejects existing and registered
file conflicts, and publishes only below `/usr/local`. No package scripts
are executed by the installer. An interrupted publication may leave partial
payloads and a retained lock; automatic recovery, native crash qualification,
trusted clock establishment and upgrades remain unimplemented. Removal checks
registered payload digests, modes and ownership before unlinking files, and
retains directories. An interrupted removal retains a private transaction
record and blocks subsequent mutations; automatic repair is not implemented.
First use, volatile storage, deleted state and restored snapshots are outside
rollback protection. See the [package format and trust policy](Documentation/packages.md).

The four package commands use static native launchers for their fixed
system shell scripts. The launchers require root and check both paths for
root ownership, non-writable-by-others permissions, expected types and the
root filesystem. They pass only a fixed environment and the command's
arguments. Kernel doas policy still applies to the native launcher; no
arbitrary privileged script execution or policy relaxation is added.
Read-only Ethernet status operations expose link state, MAC address and
counters without opening a raw Ethernet descriptor. Configuration and raw
packet access remain restricted; the existing inet pledge gate applies.
Orderly package cancellation cleans up staging before publication and defers
interrupts during publication. Forced termination, storage errors and power
loss remain outside that cleanup guarantee.

The package-only desktop uses the existing single local session model and
root-owned sticky X11 socket directory. Init creates the directory when
absent and rejects symlinks, foreign ownership and unexpected modes before
changing permissions or removing stale sockets. Desktop packages do not
install privileged programs, login services or package hooks. An X display
manager must not run until authenticated display handoff, X11 authorization
and session teardown are implemented and tested. No raw GPU submission or
unprivileged MMIO access is added.
