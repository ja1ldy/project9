<!-- Project9 contributions are under ISC. See LICENSE for scope and upstream terms. -->

# Stability Update 6

This AI-assisted increment builds on Update 5 plus the release manifest
hotfix. It extends the existing opt-in sandbox rather than adding a second
security framework. The i386 ABI, legacy BIOS/BTX, on-disk formats and shell
are unchanged.

## Network promises

`inet` allows IPv4 TCP and UDP sockets; `unix` allows Unix-domain stream
sockets. The dispatcher rejects unpermitted socket creation and calls without
any network promise. The syscall implementation then checks the actual file
object family before acting; this includes inherited, duplicated and accepted
sockets. Unix bind also needs `cpath`, and Unix connect needs `rpath`. Read-only
IPv4 configuration is allowed with `inet`; mutation and raw network operations
remain denied regardless of promises. Existing ordinary descriptor I/O keeps
its authority. This is not a destination firewall. See [pledge](pledge.md).

`dns` is intentionally not accepted: the current resolver uses ordinary UDP,
including connected descriptor I/O. A DNS-only restriction would need a
separate socket authority model and resolver audit. `unveil` is also not
exposed. The existing resolver and mutation locking must first be designed
and tested for per-object restrictions, including aliases, mount boundaries
and concurrent rename. No pathname-prefix or fake sandbox was added.

## Checked copies and applications

Resource-limit and signal-state syscalls now stage their records in kernel
memory using checked copyin/copyout. Socket address and option inputs and
IPv4 configuration use the same checked copy interfaces. Policy strings are
checked for a terminator after copying. Existing syscall return conventions
are preserved. Not all direct user-pointer consumers have been migrated.

`echo`, `basename`, and `dirname` now enter `stdio` pledge before processing
arguments. Existing `yes` integration is retained. Other utilities that need
path or device access remain unchanged. The release manifest already lists
all changed executables and the pledge manual; no files are added to rootfs.

## Validation

- `make check-sandbox check-resource`: parser and policy matrix, actual
  descriptor-family gate, checked copies, resource and signal-state copy
  failure injection.
- `make check-boot-root check-doas-policy check-ipv4 check-usb-storage
  check-random check-native-journal check-ext2-buffer check-pksh
  check-pksh-tilde check-re check-fb-render`: regression targets.
- Native i386 kernel/BTX builds for ext2 and xv6-fs; native libctest and
  affected utilities compile and link.
- `libctest netpledge` in the SDK test image checks IPv4 TCP and UDP loopback,
  Unix stream transfer, cross-family denial, Unix bind/connect requirements,
  configuration mutation denial, reduction and existing descriptor I/O.
  The full libc suite also runs it. Run in a disposable guest image.

QEMU, e2fsprogs and physical hardware were unavailable in the development
container. The native test is compiled, not guest-verified. Full release
packaging and ThinkPad SL510 regression testing remain for the maintainer.
Kernel stack guards, stack canaries, unveil, DNS-only promises and the
reported terminal redraw anomaly remain open; no implementation claims are
made for them. Review the patch before treating this as a secure release.
