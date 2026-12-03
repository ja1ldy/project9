<!-- Project9 contributions are under ISC. See LICENSE for scope and upstream terms. -->
# Development guide

Develop on `current`. Read [STYLE.md](../STYLE.md), [AI-POLICY.md](../AI-POLICY.md),
[CONTRIBUTING.md](../CONTRIBUTING.md) and [SECURITY.md](../SECURITY.md) before
changing privileged code. Keep patches focused; retain historical notes and
license provenance. Never commit build products or guest data.

## Where to work

| Area | Entry points | Further reading |
| --- | --- | --- |
| BIOS loader and root handoff | `boot/pc/`, `include/boothw.h`, `include/bootopts.h` | [Boot](boot.md) |
| CPU and interrupts | `arch/x86/kernel/` | [Design](design.md), [hardware](hardware.md) |
| Kernel memory | `mm/`, `include/memlayout.h`, `include/mmu.h` | [Design](design.md), [Update 21](stability-update-21.md) |
| Process lifecycle and syscalls | `kernel/`, `fs/exec.c`, `include/p9abi.h` | [Design](design.md), [libc](libc.md) |
| Privilege and isolation | `kernel/pledge.c`, `kernel/unveil.c`, `fs/sysfile.c` | [Pledge](pledge.md), [unveil](unveil.md), [accounts](accounts.md) |
| Filesystem and storage | `fs/`, `drivers/block/`, `drivers/usb/` | [Ext2](ext2.md), [RockFS](rockfs.md) |
| Graphics and input | `drivers/graphics/`, `drivers/tty/`, `drivers/input/` | [Drivers](../drivers/README.md), [graphics](graphics.md), [TTY](tty.md) |
| Networking | `drivers/net/`, `fs/local.c`, `usr/bin/dhclient.c` | [Networking](networking.md), [firewall](firewall.md) |
| Entropy | `kernel/random.c`, `drivers/entropy/`, `usr/bin/randomseed.c` | [Entropy](entropy-tls.md) |
| System startup and tools | `usr/init/`, `usr/bin/`, `rootfs/etc/` | [Userland](userland.md), [accounts](accounts.md) |
| User ABI and library | `usr/libc/`, `usr/lib/`, `include/` | [Libc](libc.md), [manuals](man.md) |
| Shell and editors | `usr/shell/`, `usr/oksh/`, `usr/editors/` | [Userland](userland.md), [oksh](oksh.md), [ed](ed.md) |
| Desktop and browser | `usr/x11/`, `usr/netsurf/` | [TinyX](tinyx.md), [desktop](desktop.md), [NetSurf](netsurf.md) |
| Image and release tooling | `tools/`, `Makefile`, `rootfs/` | [Host tools](../tools/README.md), [release](release.md) |

## Change and verify

1. Reproduce the issue on a disposable image. Preserve the existing ABI,
   error semantics and recovery paths unless the change explicitly revises them.
2. Add or update focused host regression tests covering success and failure.
   Check the [testing guide](testing.md) and Makefile `check-*` targets.
3. Compile both EXT2 and legacy kernels when touching shared kernel/boot code.
   For SDK tests build with `SDK_TEST=1`. Use `python3 tools/boot-memory-test.py`
   to check the linked kernel against bootstrap mapping limits.
4. Test QEMU and physical hardware separately. Run full libc, hardening,
   SMP, and relevant device tests. Exercise recovery and shutdown. A host
   mock does not qualify physical timing, DMA or device behavior.
5. Update the current guide, manual page if applicable, and development
   history. State exact results and any unverified cases. Use `git diff --check`
   and review the changes before committing. Do not merge an unqualified
   experimental revision to `stable`.

## Documentation conventions

Use current task guides for commands and limitations; preserve historical
updates as dated implementation records. Link new guides from the
[documentation index](README.md). Explain ownership, invariants, ABI and
failure behavior in subsystem documentation instead of narrating code in
comments. Host utilities should document their prerequisites, input files,
output behavior, whether they write media, and a reproducible test.
