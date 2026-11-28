# Security

Project9 is an experimental operating system. It has not received an
independent security audit. Do not use it to hold sensitive data or expose it
as an Internet-facing service. Use trusted release images and disposable test
storage. The desktop currently normally runs as root; general-purpose `doas`
and full Unix credential semantics are not implemented.

Report a suspected vulnerability privately to a maintainer if possible. Do
not include passwords, private keys, entropy seeds or real user data in a
report. Include the source revision, affected component, reproduction steps,
and the observed impact. Coordinate disclosure of exploitable issues before
publishing detailed reproductions. No security response SLA is promised.

See [accounts](Documentation/accounts.md), [entropy](Documentation/entropy-tls.md)
and [filesystem recovery](NATIVE-RECOVERY.md) for specific limitations.
