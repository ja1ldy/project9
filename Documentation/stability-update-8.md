<!-- Project9 contributions are under ISC. See LICENSE for scope and upstream terms. -->

# Stability Update 8

This AI-assisted increment starts with Update 7, which the maintainer reported
passing 30 checks on the ThinkPad SL510 and native QEMU tests at 32 and 256 MiB.
The maintainer subsequently reported that `reboot` powers off the ThinkPad
instead of restarting it. This update addresses plausible causes; it has not
been tested on that physical machine and the exact firmware cause is unknown.

## BIOS restart

The reboot and poweroff syscall modes remain unchanged. Permission checks and
the filesystem freeze/synchronization barrier precede either hardware action.
A failed or busy synchronization returns an error without touching reset or
power controls. Poweroff still uses the existing ACPI S5 and emulator paths.

On restart, the kernel clears the CMOS shutdown byte (register 0x0f) under the
RTC lock, clears the AP warm-reset vector at physical 0x467, and clears the
BIOS warm boot flag at 0x472. AP startup had left firmware state for secondary
CPU startup behind; clearing it before resetting requests a normal BIOS POST.
The new sequence prefers the i8042 reset line on legacy hardware, with at
most three attempts and bounded busy polling. Next it tries the existing
validated ACPI system I/O reset register if present, then chipset CF9 hard
reset (0x02 followed by 0x06, without requesting the full power-cycle bit).
Nominal 100 ms PIT delays separate reset attempts, with bounded polling if
the timer does not respond. Each method is logged. Only on the boot CPU, a
final empty-IDT exception is attempted if none works. Processor shutdown is
not a guaranteed platform reset, and the fallback is omitted on other CPUs.
If execution continues, the kernel halts rather than resuming with a frozen
filesystem. The new path does not deliberately invoke S5. Actual behavior of
firmware reset registers, the 8042 and chipset remains platform-dependent.

This is not a generic ACPI implementation: memory-space and PCI-space ACPI
reset registers, AML, and processor rendezvous for reboot are still outside
this path. Other CPUs are not explicitly stopped by this update. The reset
methods are independent of the filesystem format. No new syscall or on-disk
format is introduced. Existing manual-page paths and release sets are kept.

## Checked pledge strings

The new `copyinstr` reads through validated ordinary user page mappings into
kernel-owned memory, stopping at the first NUL or at the supplied bound.
It rejects missing pages, null or kernel addresses and unterminated strings.
The caller discards the partial destination on error. `sys_pledge` bounds each
copy by the containing user region and by PLEDGE_MAX; it no longer scans a
raw user pointer then copies the string in a separate operation. Both strings
must be successfully copied before changing the policy. Existing parser,
permissions, inheritance and monotonicity rules are unchanged. This is not a
migration of every existing string syscall.

## Verification

The following host targets passed in the development container:
`check-reboot`, `check-sandbox`, `check-resource`, `check-boot-root`,
`check-doas-policy`, `check-ipv4`, `check-usb-storage`, `check-random`,
`check-native-journal`, `check-ext2-buffer`, `check-pksh`, `check-pksh-tilde`,
`check-re` and `check-fb-render`.
The reboot test runs the actual syscall dispatch with mocked hardware actions
and the shared reset sequence with simulated ports, busy state and timing. It
covers distinct modes, privilege, invalid arguments, sync errors and ordered,
bounded fallback attempts. It does not execute real hardware resets.
The usercopy tests include cross-page strings, missing pages, exact bounds,
null/kernel addresses and nonterminated strings. Native `libctest pledge`
adds nonterminated promise cases and retains cross-page success and policy
checks. Both i386 kernel/BTX configurations and the native libc test, reboot
and halt binaries built. `python3 tools/boot-memory-test.py` passed with 1221
free bootstrap pages and 508 needed for the maximum mappings.

## Runtime qualification

Build the SDK image and test `libctest pledge`, the full `libctest` suite and
stability on QEMU before flashing a spare USB drive. In direct-storage QEMU
mode, write a test file, synchronize, run `reboot`, wait for the boot menu,
log in again and verify the file. Repeat the restart, then test `poweroff`
separately. The same emulator process must remain running for snapshot data
to persist. Do not pass `-no-reboot`. The existing storage-test harness also
checks persistence across two reboots on disposable images.

On the SL510, first use RAM rescue and check whether `reboot` returns to BIOS
POST or the Project9 menu without pressing the power button. Repeat in direct
USB boot (keep the USB connected). Finally verify `poweroff` still switches
power off. If a reset still powers off or hangs, record the last `reboot:` line,
whether the power LED extinguishes and whether POST resumes automatically.
Keep Update 7 recovery media; do not install onto the internal disk yet.

QEMU and e2fsprogs are unavailable in the development container. Full release
build, actual restart and physical hardware tests remain pending. Unveil,
kernel stack guards, canaries and DNS-only pledge are not implemented here.
