<!-- Project9 contributions are under ISC. See LICENSE for scope and upstream terms. -->

# Stability Update 5

Baseline: Update 4 plus its boot-host compatibility patch, following the
reported QEMU and ThinkPad SL510 verification. The new code is development
code and has not yet been booted. Substantial AI-assisted changes follow
STYLE.md; maintainers must review the implementation before merging.

## Changes

- Kernel-enforced, opt-in pledge syscall 126 with eight supported promises,
  irreversible policy reduction, checked arguments and fork/exec inheritance.
- Fail-closed syscall allowlist; new device opens, privilege elevation,
  installer operations and network syscalls denied in pledged processes.
- Disable core dumps for pledged processes. `yes` opts into `stdio`.
- Shared `copyin` / `copyout` helpers in `mm/usercopy.c`. Range preflight
  validates every page's user and write permissions before copying; copies
  use kernel aliases of ordinary user pages, reject device mappings, and
  avoid partial writes on invalid later pages. Syscall argument fetches now
  use `copyin`; other direct pointer users are not converted in this increment.
- Document the security model and limitations in [pledge.md](pledge.md).
- Correct stale README and SECURITY descriptions of the memory ceiling and
  credentials from Update 4.

Kernel text/rodata were already mapped read-only, with CR0.WP enabled by
both bootstrap and AP startup. No change to these protections is needed here.
The existing kernel stack allocation is unchanged; a real guard page needs
an alternate stack mapping or a deliberate direct-map hole. NX, canaries,
`unveil`, network promises, signal restart semantics and legacy pksh feature
work are deferred. The 1984 MiB non-PAE ceiling and i486 build baseline are
unchanged. No new dependencies, filesystem format or firmware requirements.

## Host verification

The following targets passed in the development environment:

- `make check-sandbox check-resource check-boot-root check-doas-policy`
- `make check-ipv4 check-usb-storage check-random check-re check-fb-render`
- `make check-native-journal check-ext2-buffer check-pksh check-pksh-tilde`
- Native ext2 and legacy xv6 kernel ELF and BTX boot images compiled.
- Native SDK `libctest` and `yes` compiled and linked.

QEMU and e2fsprogs are unavailable in the development environment. Full
release generation, guest syscall enforcement, low-memory runtime behavior,
SMP stress, USB and physical ThinkPad verification must be repeated by the
maintainer. Host policy tests are not evidence of a complete sandbox audit.

## Guest qualification

After applying the patch, run `make check-sandbox`, clean rebuild using
`make -j4 ARCH=i386 PKSH=legacy SDK_TEST=1`, and build the release.
Boot `build/i386/libc-install.img` with QEMU snapshot protection, sign in as
root, and run:

```
libctest pledge
libctest credentials
libctest nproc
libctest inodepool
libctest
stability
stability hardening
stability smp
yes | head -1
poweroff
```

Expect `PLEDGE TESTS PASSED` and the earlier success markers. `yes | head -1`
should print one `y` and return to the prompt. Repeat the focused pledge and
libc tests with 32 MiB and 2048 MiB guests; use a 256 MiB or larger guest for
RAM rescue and general stress. Keep the known-good Update 4 physical media
before testing Update 5 on the ThinkPad.
