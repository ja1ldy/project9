# Native oksh 7.9

The portable Korn shell from the supplied oksh 7.9 release is vendored under
`usr/oksh/vendor/oksh-7.9`. The upstream parser, interpreter, builtins, job
control, emacs and vi editors are built using the Project9 SDK and statically
linked for i386. Upstream source notices and manuals are retained.

The port is opt-in until it passes guest runtime qualification. Build and
release with the same option:

```
make check-oksh
make -j4 PKSH=oksh
make PKSH=oksh release
```

`/bin/pksh` is then oksh and `/bin/sh` points to it. The original shell is
installed as `/bin/pksh-legacy`. Build with `PKSH=legacy` (the default) to
return to the original, modernized PKSH interpreter. No network fetch or host libc linkage is needed.
The upstream history file is `~/.oksh_history`, not the old shell's history.

The kernel changes add foreground process group ioctls, atomic signal waiting,
alarm delivery and tick-based CPU time accounting. The SDK adds password
record enumeration, terminal process group functions and exclusive history
locking. Temporary files are created exclusively with mode 0600; when trusted
entropy is unavailable, names are predictable, but existing files cannot be
opened or overwritten by this creation path. Only use trusted temporary
file directories. `ftruncate` supports zero length, not arbitrary resizing.

Project9 has real, effective and saved credentials, bounded dynamic process
and descriptor tables, and partial signal restart support. Nested caught
signal delivery, most resource limits, and full POSIX behavior remain
limited. This is not a security audit. Update 19 adapts selected upstream
field splitting, descriptor saving and editor behavior to the original
PKSH interpreter without changing the default shell. See
[Update 19](stability-update-19.md).

The host test builds the upstream sources in a temporary directory and runs
scripting and PTY job-control tests using the host kernel. The native build
uses the Project9 kernel ABI instead and must be tested in a guest. On a
fresh test install run:

```
print "$OKSH_VERSION"
pksh /usr/share/doc/oksh/smoke.sh
sleep 60
```

Stop sleep with Ctrl-Z, run `jobs`, `bg`, `fg`, then Ctrl-C. Check command
history after logging out and back in, both editors, `startx` and an xterm,
`doas id`, a reboot and a clean shutdown. Do not replace a valuable installed
system before this qualification. The full upstream reference and notices
are installed under `/usr/share/doc/oksh`.

## legacy editor compatibility

The legacy editor additionally adopts oksh 7.9 emacs mode's Ctrl-G abort
binding. It discards the current line and any pending continuation, restores
the terminal, returns status 130 to the interactive loop and does not write
the discarded text to history. It does not change the shell parser or the
default interpreter. Host editor tests cover cancellation and the following
successful line; native console and PTY verification remain required.
