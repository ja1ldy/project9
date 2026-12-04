<!-- Project9 contributions are under ISC. See LICENSE for scope and upstream terms. -->

# Validation

Earlier development revisions of Project9 were built with GNU Make and GCC
and exercised under QEMU's x86 system emulator. Those runs included the
inherited `usertests` suite, together with focused checks for
the new userland, account handling, TTY editing, signals, core dumps
and graphics. For v0.2, use `v02test` as root with the default mask
of 022. It covers file permissions, group inheritance, child status,
and signal delivery. A passing run prints `V0.2 TESTS PASSED`.

Run `ttytest` from the console to check terminal attributes, invalid
requests, and viewport changes. The expected result is `TTY TESTS PASSED`.
The inherited `forktest`, `stressfs` and `zombie` sources are not part of
this distribution. Use the included `usertests` and focused regression suites.

For the development stability suite, run `stability` in a quiet guest
using a disposable disk. After shutting down, check that image offline.
See [stability and recovery](stability.md) for expected
results and crash diagnostics.

## Reproduce the interactive checks

1. Build a fresh image with `make release` and boot a copy in QEMU using
   the [release guide](release.md). Set the root password
   and sign in. Run `pwd`, `id` and `whoami`.
2. Run `echo xyz | tr a-z A-Z | tee /tmp/sample`, then
   `stat /tmp/sample` and `cat /tmp/sample`. Check the pipelines
   `seq 3 | sort -r | uniq -c` and `echo extra >> /tmp/sample`.
3. Run `ed`. Insert lines, substitute text, press Ctrl+C, print the text
   again, then write and quit. Reopen the file to check its contents.
4. Run `sleep 30 | cat`. Press Ctrl+Z, run `jobs`, and use `fg` to
   resume. Press Ctrl+\ to quit the job and list the resulting private
   `core.PID` files. Repeat with Ctrl+C to interrupt without dumping.
5. Try Ctrl+H, Ctrl+U, Ctrl+W, Ctrl+R and Ctrl+L on an uncommitted shell
   line. At `cat`, enter a quoted Ctrl+D with Ctrl+V Ctrl+D, then Enter.
   Send an unquoted Ctrl+D on the next line to exit `cat`. Pause a
   command's console output with Ctrl+S and resume it with Ctrl+Q.
6. As root create a user with `useradd`. Sign in as that user and change
   the password with `passwd`. Verify the new password on the next login.
   Check that writing into `/bin`, reading `/etc/shadow` and entering
   `/root` fail for the unprivileged user.
7. In the graphical QEMU console, run `clear` and `seq 80`. The lower
   lines and the next shell prompt should appear in Spleen after
   scrolling past one full screen.
8. Run `usertests` from the shell on a disposable image. The suite uses
   a private directory under `/tmp` and removes its test files when it
   finishes. It should print `ALL TESTS PASSED` and return status 0.
   Run it again on the same image to check that cleanup worked. After
   stopping the guest, run `python3 tools/installimage.py --check` with
   the path to the disk used in the test.
9. Run `printf '\033[31mRED\033[0m\n'` in the graphical console. Only
   the word RED should appear in red. Then run `printf '\x1b[2J\x1b[H'`
   to clear the display and return the cursor to the top left.

## Check terminal and window responsiveness

Boot with QEMU's graphical display. At the console, hold Enter through
several screens of prompts, then release it and run `echo ready`. Repeat
in the terminal opened by `startx` and in `startx xterm`.

In FVWM or the optional Window Maker package, drag a terminal by its title bar, then release it and type a
command. The move should finish at release, uncovered areas should
redraw, and the terminal should accept input immediately.
Run `stability desktop` from the console for the PTY and X11
infrastructure checks.

Run `make check-x11-clients` for the host bridge admission, saturation and
slot reuse tests. On a disposable native desktop with `xapplications`
installed, open at least twelve xeyes clients in sequence, close one and
open another. Check that existing windows remain responsive. Test xterm
separately because it consumes a PTY.

## Sandbox checks

Run `make check-sandbox` for the host policy and checked-copy tests. Boot a
disposable SDK test image and run `libctest pledge`, followed by `libctest`.
Expect `PLEDGE TESTS PASSED`. Test `yes | head -1` to exercise the opted-in
`yes` utility with an inherited pipe. See [Update 5](stability-update-5.md).

## Native PKSH checks

Run `make check-pksh check-pksh-tilde check-pksh-interpreter` on the host.
Repeat with `P9_PKSH_UBSAN=1 make check-pksh-interpreter`. In a writable
scratch directory on a disposable guest run
`pksh /usr/share/doc/pksh/smoke.sh`. Test `sleep 30 | cat` with Ctrl-Z,
`jobs`, `bg`, `fg` and Ctrl-C. Repeat from the console and an xterm, test
Tab, Ctrl-R, Ctrl-T and history after login, then clean shutdown and reboot.
Repeat on the ThinkPad SL510 after QEMU qualification. The host adapter
cannot verify native terminal process group behavior.

## Kernel hardening (Update 20)

Run `make check-kernel-hardening check-sandbox check-signal-restart`.
The native `libctest execsecurity` fixture suite creates exclusive temporary
ELF files in `/tmp` and checks a sparse executable, rejected writable-executable
segments, excessive program headers, unmapped-hole and readonly-text faults.
The process layout test requires root to exercise a child with different
credentials. Two deliberate user protection faults are expected; a kernel
panic is not. Use fresh disposable storage if a previous interrupted test
left `/tmp/libctest-elf` behind.

Verify one `cpuN: SMEP enabled` or `cpuN: SMEP unavailable` line per online
CPU in `dmesg`. Run QEMU with a CPU advertising SMEP, repeat with SMEP
masked, and run on the SL510. Check direct disk and RAM rescue, SMP,
low-memory boot, desktop, firewall, reboot and shutdown. Do not deliberately
force a supervisor execution fault on a running system.

## Performance and shared mappings (Update 21)

Run `make check-performance check-kernel-hardening check-rockfs` on the host.
Boot a disposable image in QEMU with 256, 32 and 10 MiB and two CPUs; also
exercise a 2 GiB guest (the same direct-map ceiling applies). Run `libctest`,
`stability hardening`, `stability smp`, `stability perf`, `free` and `poweroff`.
The hardening suite now deliberately reads a supervisor address in a child
and expects SIGSEGV. Repeat on SL510, including USB hotplug from RAM rescue,
networking, framebuffer and X11. Requalify disposable EXT2 and RockFS target
installs and check them offline; do not test on the internal disk.

## Automatic graphics and rescue networking (22c integration)

Run `make check-boot-video check-boot-logging check-gm45 check-fb-render
check-ipv4 check-random check-sandbox check-kernel-hardening` and build with
`SDK_TEST=1`. Boot each numbered menu choice on a disposable SL510 USB;
expect a switch to 1366x768 only when the existing hardware checks pass.
Use `boot fb=vesa` and `ram fb=vesa` to test recovery. Test QEMU and a
non-GM45 machine separately; expect their original framebuffer geometry.
Run `libctest netpledge` before the full `libctest` in each root mode,
including an unseeded RAM rescue guest. Record `randomseed`, `ifconfig -a`,
`dmesg` and the first failing subtest if any. See [graphics](graphics.md)
and [networking](networking.md). The host suite cannot establish actual
GPU transition timing or external Ethernet connectivity.

## GM45 graphics memory

Run `make check-gm45` for both the isolated GGTT ownership harness and
the existing native modesetting and brightness tests. Then qualify all
three automatic boot modes, `fb=vesa` recovery, non-GM45 fallback and
X11. A pinned scanout diagnostic alone is not sufficient: check the
actual framebuffer geometry, console, brightness and guest security
tests. See [graphics memory](graphics-memory.md).

## Package infrastructure

Run `make -j4 check-pkg check-netclient check-installer-sets`. The package
fixtures use the same BearSSL sources as the guest and independently generated
OpenSSL signatures and certificates. They exercise raw HTTPS compatibility,
strict response framing, exclusive publication and signature rejection.
See [package infrastructure](packages.md) for native qualification and
format limits.

Run `make check-pkg-plan check-pksh-interpreter` for signed index grammar,
expiry, dependency graph, gzip/USTAR validation and verification-only shell
frontend fixtures. The rollback tests cover generation advancement, replay,
key binding, malformed state, insecure file modes and interruption artifacts.
No packages are installed by these tests. Native rollback persistence and
crash behavior must be qualified on disposable persistent storage.

For staged package installation, run `make check-pkg-plan` for the signed
installation, ownership, duplicate, conflict and stale-lock host fixtures.
Package installation and publication fixtures use a fixed host umask so
secure directory modes do not depend on the developer account. The planner
fixtures explicitly reject group-writable installation parents.
Run `make check-pksh-interpreter check-installer-sets` for both frontends and
base-set packaging. Native installation, persistence and interrupted
publication require disposable guest tests; see [packages](packages.md).

`make check-pkg-plan` also checks modified, missing, hard-linked and symbolic-link payload rejection, successful removal and shared directory preservation. Native reboot and interrupted-removal recovery require separate guest tests.

Test the browser package with `tools/pkg-publish-test.py` using its real archive. Installer fixtures reject obsolete set metadata and omit the browser; package startup and local and HTTPS navigation require guest tests.

`check-new-userland` also tests legacy command error statuses, `head` counts and short output writes through host adapters.

### minimal installation administration

Install the minimal profile on a disposable disk and boot from that disk.
Check `pfetch`, `ifconfig`, `ping`, `df -h` and `mount`. Sign in as a local
administrator, use `doas pkg_add hello`, `doas pkg_info hello`,
`doas pkg_check hello` and `doas pkg_delete hello`. Verify that a user without
an applicable doas rule cannot run these privileged commands. Check that
unprivileged `login` returns an error without prompting and that exiting the
session returns to the original login prompt. Repeat on ext2 and RockFS.
Compare installer page redraws on the framebuffer console and serial terminal.

## package-only desktop qualification

Build a fresh release and a signed test repository. Install the minimal
profile on disposable ext2 and RockFS targets, verify the sticky socket
directory, log in as an ordinary local administrator and install the four
packages in the documented order. Run startx, xterm, xsetroot, xclock and
p9font. Exit the session, log out and back in, then reboot and repeat. Check
pkg_info and pkg_check after the reboot. Remove the packages in reverse
order and confirm console login and base programs remain functional.
Repeat the existing desktop-profile test and verify the local package paths
separately on a system with both sets. Exercise a missing dependency and an
unsafe socket directory on disposable storage. See [desktop](desktop.md).
Do not count host archive tests or QEMU Bochs tests as GM45 qualification.
