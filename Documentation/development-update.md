# Development update

This change extends the i386 development baseline. It is not a stable release.

- Account records retain their 512-byte format; formerly reserved bytes store up to 16 supplementary groups. Older records with zeroed reserved bytes remain readable. Login installs the group list before dropping privileges. `usermod -G` replaces it.
- The installer can provision a password-protected root account and one local user on the target filesystem. An explicit administrator choice writes a restricted doas policy. The default is to defer setup and grant no privilege escalation.
- The restricted native doas interface authenticates and performs a kernel-mediated exec. It is not the OpenBSD implementation; see accounts.md and SECURITY.md for limitations.
- xcalc and xmem provide a calculator and a memory monitor, with menu entries and manuals.
- pksh supports shift, leading pipeline negation and braced positional parameters. It remains the native shell, not oksh; full POSIX conformance is not claimed.
- ext2 directory lookup reads each directory block once per search rather than repeatedly reading headers and names. It retains entry validation and the existing journal and cache semantics.
- Framebuffer glyph rendering uses bulk pixel copies and deferred repaint writes only changed spans. Real hardware timing has not been measured.

## Verification

Host tests cover the policy parser, calculator arithmetic, shell expansion,
installer account screens (including hidden passwords and cancellation),
framebuffer pixel output and ext2 directory cache coherence. The existing
ext2 buffer regression exercises 802 simulated power-loss boundaries.
The guest `v02test` now checks supplementary group inheritance and negative
credential changes. Run it as root in a disposable installed guest.

A build and host tests do not establish that privilege escalation is secure.
Before relying on these changes, run a fresh installation, verify account
login and reboot persistence, try denied and permitted doas rules with an
ordinary user, check wrong passwords and untrusted executable paths, and
exercise the X applications and console on QEMU and real hardware. Use a
fresh test disk rather than your existing installation. QEMU and e2fsprogs
were not available in the development verification environment.
