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
independently provisioned public key. The verification-only frontend checks the index schema, dependency graph,
expiry and archive integrity and structure. Persistent rollback protection,
trusted clock establishment and safe installation are not implemented. Do not extract downloaded packages as root. See the
[package format and trust policy](Documentation/packages.md).
