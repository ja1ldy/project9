# 0.6 — framebuffer and pksh foundations

The BIOS bootstrap now reads four 64-sector chunks (128 KiB maximum raw
kernel), each within a physical 64 KiB window. Real-mode VBE queries the
standard 0x118, 0x115 and 0x112 modes in order, requesting a linear 24/32-bit
RGB framebuffer. The mode info buffer is at 0x6000, outside the E820 map.
Option 4 in the BIOS menu explicitly selects normal boot with VGA text.
A failed BIOS mode selection falls back to VGA text. An invalid framebuffer
handoff after mode selection retains serial output; reboot using option 4
if the graphical screen is blank. Hardware testing is still necessary.

The kernel validates width, height, pitch, RGB masks, aligned physical base,
address bounds and overlap with reported RAM before mapping the framebuffer
as supervisor-only, cache-disabled MMIO (NX when supported). The display
uses 10x20 fixed ASCII cells, black background, light grey text, a cursor,
CR/LF/backspace, wrapping and logical scrolling without reading MMIO.
The bitmap is derived by resampling the original Project9 archive's licensed
Spleen 12x24 glyphs. It is not the original X11 misc-fixed 10x20 font.
Serial remains available. This is not a full terminal emulator or X server.

`make check` includes a host framebuffer regression test with synthetic
mode data, mocked MMIO mappings, rollback, rendering, cursor, scrolling and
pitch/padding bounds checks. `P9_REQUIRE_FB=1 make smoke` requires the real
VBE attach marker in addition to the interactive shell smoke test. Test
normal graphical boot and menu option 4 on the QEMU VGA display. The host
renderer tests do not demonstrate actual BIOS or physical display behavior.

`usr/bin/pksh/` contains the supplied oksh source fork, default executable
name `ksh`, PKSH_VERSION, conventional #/$ prompt and no mandatory pledge.
The three missing NO_CURSES guards in emacs.c, vi.c and var.c are fixed,
so full shell editing code can be built without curses. Existing privilege
checks and all kernel protections are retained. Run `make check-pksh` for
host tests; this Linux executable is NOT a Project9-native executable.
The installation target is /bin/ksh after the libc and kernel POSIX port.
No xv6 or RockFS has been added. Next: storage/VFS, descriptor and process
APIs, libc, signals, termios, terminal escape handling, and native pksh.
