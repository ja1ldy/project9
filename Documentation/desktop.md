<!-- Project9 contributions are under ISC. See LICENSE for scope and upstream terms. -->

# X11 desktop

Boot the ext2 release with a graphical console. Log in
as a normal local user and run:

```sh
stability desktop
startx
```

`startx` invokes `xinit`. It starts Tiny-X on display `:0` and opens
FVWM. Open xterm from the desktop menu to run the regular Project9 shell on a PTY. From
that shell, try `stty -a`, `vi /tmp/notes` and
`xsetroot -solid '#25495e'`. Select **End X session** from the desktop
menu or press Ctrl+Alt+Esc to restore the console.
After an unclean exit, the socket inode may remain. Confirm the server
has exited before removing `/tmp/.X11-unix/X0`.

`tinyx :0` can also be started directly. A client launched separately
can use `DISPLAY=:0`. The server listens at `/tmp/.X11-unix/X0` on
AF_UNIX. The root-owned sticky directory allows the local user to bind
a private socket. The kernel grants display and input access to the local
login session, and init cleans stale socket inodes between logins. The
server continues to support its pipe-client demo
and `tinyx --check`.

## Desktop and optional clients

| Program | Included features |
| --- | --- |
| `xinit`, `startx` | Start display zero with the terminal, FVWM or an explicitly named client |
| `fvwm` | OpenBSD's FVWM 2.2.5 core with window frames, focus, movement, resize and a desktop menu |
| `xterm` | Upstream VT terminal emulator with a Project9 PTY |
| `vi`, `ex`, `view` | nvi2 2.2.2; Neatvi remains available as `neatvi` |
| `netsurf` | Optional native graphical web browser installed with `pkg_add netsurf` after publication |
| `p9font` | FreeType 2.14.3 TrueType rasterization with the bundled DejaVu Sans Mono font or a local font file |
| `xdpyinfo` | X11 version and root screen geometry |
| `xsetroot` | Upstream X.Org root colors and patterns |
| `xset` | Upstream X.Org core display settings |
| `xhost` | Upstream X.Org access control requests for the local display |
| `xmodmap` | Upstream X.Org keyboard and modifier maps |
| `xrdb` | Upstream X.Org resource database with plain resource files |
| `xeyes`, `xclock` | Upstream X.Org Athena clients |
| `xwininfo` | Root or window geometry and optional children |
| `xprop` | Read the focused window's name, icon name and class. Use `-root` or `-id` to select another window |
| `xkill` | Close a client by window ID |
| `xrandr` | Query RandR mode information |

The installation image includes Tiny-X, FVWM, xinit, startx, xterm and the
standalone X clients. The x11 and xterm sets install these on a desktop or
development profile. Minimal and server profiles remain console-only.
NetSurf and Window Maker are optional packages; the editors remain a separate release set.
The compact display utilities use Project9's protocol client code.
FVWM, xterm and the imported X.Org clients use X.Org Xlib. The desktop programs are static ELF32
executables for the i386 kernel.

Run `clear` to clear the terminal window. `man sleep`, `less /etc/motd`
and `cat /etc/motd | less` page inside the graphical terminal. Press
`q` to quit the pager. `sleep 30` waits in seconds. Use `sleep -t 30`
for the old tick-based behavior.

## Repository desktop packages

The desktop package targets use the same static i386 builds as the release,
except for a separate xinit compiled with `/usr/local` paths. No package
writes into `/etc`, `/usr/X11` or `/tmp`. The four archives have disjoint
regular file ownership and may share directories. Install them in this order
from an authenticated current repository after publication:

```sh
doas pkg_add tinyx
doas pkg_add xbase
doas pkg_add fvwm
doas pkg_add xapplications
startx
```

| Package | Contents under `/usr/local` |
| --- | --- |
| `tinyx` 1.0 | `bin/tinyx` |
| `xbase` 1.0 | `bin/xinit`, `bin/startx`, `share/X11/xinit`, C locale and DejaVu Sans Mono |
| `fvwm` 1.0 | `bin/fvwm`, `share/fvwm/fvwmrc` |
| `xapplications` | `xterm`, `xsetroot` and the 17 other standalone X clients |

Dependencies are manual until the package manager implements dependency
installation. The `xapplications` 1.0 archive already published remains usable;
its p9font needs an explicit font path on a minimal install:

```sh
p9font /usr/local/share/fonts/truetype/DejaVuSansMono.ttf
```

The new build target produces xapplications 1.1, which recognizes the local
font automatically. Do not replace a signed 1.0 archive or republish the same
package name until version transitions are supported. Both font locations are
fixed; Xlib also checks the fixed local locale directory without enabling
user-supplied locale search paths. Window Maker and NetSurf remain separate
ports and need independent qualification on a package-only desktop.

The base installation now includes `/tmp/.X11-unix` even without X11.
Updated init creates it when absent, verifies root ownership and the sticky
mode, and does not follow symlinks or repair an untrusted directory. On an
older minimal install with no socket directory, use the physical root console
before logging in as an ordinary user. Check that `/tmp` is root-owned with
mode 1777 and that the path does not already exist, then create it:

```sh
mkdir /tmp/.X11-unix
chmod 1777 /tmp/.X11-unix
```

If the path already exists, do not remove it or chmod it blindly. Inspect its
type and ownership. The server itself refuses an unsafe directory.

The packaged startx and xinit select `/usr/local/share/X11/xinit/xinitrc`
and `xserverrc`; the default client script runs local FVWM with its packaged
configuration. User startup files still take precedence. On a base desktop,
`/usr/X11/bin` comes first in the normal PATH; use `/usr/local/bin/startx`
explicitly to exercise the packaged session. Do not run two servers on :0.

Build after committing all source files:

```sh
make ARCH=i386 PKSH=legacy desktop-packages
make check-desktop-packages check-xsession check-x11-cleanup
make check-desktop-archives
```

The archives appear in `build/i386/packages`. Each contains original notices
and a source revision record. The host tests check deterministic archives,
regular-file ownership, invalid executable rejection and session script
argument preservation. The archive test signs the four actual builds with a disposable key, installs
all of them together, checks their files and removes them in a host sandbox.
These tests do not establish native GUI compatibility.

## Kernel interfaces

* AF_UNIX stream sockets are filesystem entries on ext2. They provide
  bind, listen, accept, connect, shutdown, select and poll. Pathname
  unlinking affects future connections while open connections retain
  their endpoints. AF_INET connects in-kernel streams to IPv4
  `127.0.0.1` on explicit ports. The loopback stream implementation has no
  external packet-level TCP. Revision 10 adds separate AF_INET UDP
  datagram sockets and an experimental IPv4 path on em0; X11 continues
  to use the original local stream implementation.
* PTYs are allocated by `openpty` or through the named
  `/dev/ptyp0` … `/dev/ptyp7` and `/dev/ttyp0` … `/dev/ttyp7`
  pairs. The slave supports a controlling session, raw and canonical
  reads with `VTIME=0`, and window-size and termios ioctls.
  The master reports resize and input signals to the foreground
  process group. A background job reading from its controlling PTY
  stops with SIGTTIN.
* Private anonymous and snapshot file mappings use a roughly 1 GiB
  reserved arena below `0x80000000`, with up to 64 records and
  128 MiB per mapping subject to available physical RAM. They allocate
  pages eagerly. Partial unmap works within a single existing mapping.
* Ext2 supports direct and single-, double- and triple-indirect blocks.
  The signed offset ABI limits a file to just under 2 GiB, subject to
  available disk space. The release validator caps each executable
  slice at 64 MiB. The older xv6 filesystem profile retains its
  original 70 KiB file limit.

## Writable disks

`make` defaults to a 128 MiB universal root partition (124 MiB ext2 and
4 MiB native undo journal). Disk, direct Live disk and RAM rescue modes use `install.img`.
Fresh journaled partitions can span supported MBR and ext2 geometry.
Above 128 MiB use disk or direct Live disk boot rather than RAM rescue. Existing unjournaled images are not converted automatically.

## X11 session selection

Plain `startx` runs `$HOME/.xinitrc` when present. The release includes
`/root/.xinitrc` and a system fallback at `/etc/X11/xinit/xinitrc`.
Copy the system script to `~/.xinitrc` to customize the session. You can
also point `XINITRC` to a different script. Keep the session's main
program in the foreground, for example `exec fvwm -f /etc/fvwmrc`.
The default script executes FVWM. Every base X11 installation includes it. The package-only session requires the fvwm package.
A missing executable is an installation error, not a reason to substitute another session.

The optional `$HOME/.xserverrc` or `XSERVERRC` selects the server script.
The system fallback `/etc/X11/xinit/xserverrc` executes Tiny-X and forwards
its arguments. `startx` retains the upstream xinit command line, for
example `startx xterm -- :0`. The full upstream startx cookie setup is
not used because this release uses the protected local display socket,
not Xauthority authentication.

Window Maker is no longer shipped; see [the port notes](windowmaker.md) for the optional repository package.

Click the desktop or press Ctrl+F12 to open the Project9 menu. Press
`t` for another terminal, `x` for an xterm, or `e` to end the session.
`startx --fvwm` explicitly selects FVWM, independent of the selected rc. Use `startx --fvwm xterm`
to launch an xterm in that session, or `startx fvwm -f /path/to/fvwmrc`
to launch a separate configuration. The optional `--` still separates
client arguments from X server arguments.

This build imports the FVWM core from OpenBSD's Xenocara tree at
`7456bbaae1fa092bdb63696d50646206d4983d7c`. It uses a Project9 shading
helper and the included local-socket Xlib build. The upstream notices are
in `/usr/X11/NOTICES`. The shipped build uses core fonts and contains the
window manager and the Project9 menu. Optional FVWM modules, XPM icons
and Shape are outside this build.

Tiny-X continues to use the boot framebuffer and the existing input
drivers. The local Xlib build supports a single local display and core
font handling.

## X.Org Xlib and xterm

The ext2 release includes X.Org libX11 1.1.5 and upstream xterm patch 412.
Xterm uses Xt and Athena widgets and opens a Project9 PTY for the shell.
It runs on the i386 kernel. Start an xterm session with

```sh
startx xterm
```

In FVWM, open the Project9 menu and select **XTerm**. From a terminal
inside X, run `xterm -version` to see the upstream version.
Run `stty -a` in xterm to see the PTY dimensions. Type `exit` in the shell
to close the window.

`make` builds `libX11.a` and installs the public X11 headers
into the architecture's SDK. The release includes both in
`sdk.tar.gz`. Build an Xlib client with the SDK's i386 compiler
flags and link `crt0.o`, the client object and `libX11.a` before
`libc.a` and `libm.a` in a linker group. Use the SDK's
`user.ld` as the linker script. For example, from the source directory
after `make ARCH=i386`:

```sh
sdk=build/i386/sdk
gcc -m32 -ffreestanding -fno-pie -fno-pic -fno-stack-protector \
  -nostdinc -isystem "$(gcc -print-file-name=include)" \
  -I"$sdk/include" -c client.c -o client.o
ld -m elf_i386 -N -s --gc-sections -T "$sdk/user.ld" -o client \
  "$sdk/crt0.o" client.o --start-group \
  "$sdk/libX11.a" "$sdk/libc.a" "$sdk/libm.a" --end-group
```

The port uses static linking, the local display socket, core X fonts
and the C locale. Upstream xterm features that need Xft, XIM, a system
terminfo database or an X session manager are outside this build. The
SDK is an i386 Xlib SDK for both release profiles. Upstream notices
are included in the X11 release directories and the SDK.


## X.Org tools and terminal updates

The original X.Org clients are statically linked with the Project9 X11 SDK.
Xinit uses Project9 process groups and waits for the local display socket.
The default `PATH` includes `/usr/X11/bin`. The `.xinitrc` file and
the `--` delimiter follow BSD/X.Org conventions. Project9 also accepts
client names from `PATH` and the `--fvwm` shortcut. The supplied
`.xinitrc` uses standard `sh` syntax and can run on a BSD system with
FVWM installed. `xrdb` loads and merges plain X resource files without
a C preprocessor. The kernel's local socket permissions govern access
to the display.

Cooked PTYs enable `OPOST | ONLCR` by default. The slave stream turns a
line feed into a carriage return followed by a line feed, including echo.
Raw mode leaves line feeds untouched. PTY writers notify readers at the
end of a batch and before waiting for space. xterm is the default X11 terminal.

The native socket bridge admits up to 32 simultaneous X11 connections,
independent of the eight pending connections in the listener backlog.
A connection is not a window; a client can create many windows, and window
managers may open multiple connections. When all slots are occupied the
server logs the limit and closes only the new connection. The eight-PTY
limit remains separate. Actual capacity also depends on process, memory
and descriptor availability.

Tiny-X dispatches buffered X11 requests before waiting for more input.
It tracks small damage rectangles and copies contiguous full-width
updates in one pass. Idle polling makes no framebuffer copy. Large
copies use the SDK's cached CPUID and OS state check to select AVX,
SSE or the integer fallback.

## Process monitor

`top` comes from OpenBSD's port of the original Berkeley Unix process
monitor. Its Project9 backend uses the process snapshot syscall and
reports online CPUs, free memory and uptime. CPU usage counters and
load averages are unavailable. Use `top -b -d 1` for one plain-text
snapshot or `top` at the Project9 console or a VT100-style terminal for
the interactive view. The release contains i386 executables.
The default refresh interval is half a second. Use `top -s 2` to sample
every two seconds.

The installer and top use the private native curses subset for window
and cursor operations, screen updates, input and resize. The public SDK
uses the OpenBSD implementation described below.

The Project9 logo and X resource overrides for the Xenodm port are in
`usr/x11/apps/xenodm`. The resources specify a flat black-and-white
login widget and retain the original XPM. They are source assets only,
not a built or installed display manager. The release continues to boot
to console login; the X server authorization and secure authenticated
session handoff must be implemented and verified before enabling XDM. A future xdm belongs in xbase, with an
optional explicitly enabled login service. Require a trusted-entropy
per-session cookie, verified credential drop and display/input ownership
handoff, bounded authentication retries and complete cleanup after logout.
Do not start a root greeter using the current single-user server.


The SDK includes the supplied OpenBSD ncurses 6.4 source as the narrow
character `libcurses.a` with standard headers. The former
`libopenbsd-curses.a` name and `include/openbsd-curses` headers remain
compatible. `cursestest` exercises the upstream library and the project9
terminfo entry. The framebuffer console reports its actual geometry,
and supports nondestructive backspace and CSI erase characters. Test
with arrow keys and q to exit in the native graphical console or xterm.
Wide-character support and the terminal database compiler remain unported.

## Performance and browser troubleshooting

See [NetSurf and desktop performance](netsurf.md) for the shadow framebuffer,
CPU optimizations, offline browser test, host regression checks and KVM options.
