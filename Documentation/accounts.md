<!-- Project9 contributions are under ISC. See LICENSE for scope and upstream terms. -->

# Accounts and permissions

Provision each writable filesystem from its console. On first boot, the
login program prompts for a root password and confirmation. Then sign in
as `root`. Passwords must contain 12 to 96 bytes. The console disables echo
during password entry. Failed logins incur a delay, which grows after
three consecutive failures.

| Command | Behavior |
| --- | --- |
| `useradd [-g GID] NAME` | Root creates a local account and private `/home/NAME`. The name starts with a lowercase letter and can contain lowercase letters, digits, underscores and hyphens. Limit 14 bytes. An optional numeric GID sets the primary group. |
| `usermod -G GID[,GID...] NAME` | Root replaces supplementary numeric group memberships; use an empty argument to clear them. Changes take effect at the next login. |
| `passwd` | Changes your password. A non-root user enters the current password first. |
| `passwd NAME` | Root resets the named user's password. |
| `id`, `whoami` | Show identity information without exposing credential material. |
| `exit` or Ctrl+D | Signs out of the shell. |

The kernel stores the credential database in `/etc/shadow`, which normal
file APIs cannot read, modify or link. Each password uses
PBKDF2-HMAC-SHA-256 with 600,000 rounds and a 16-byte per-record salt.
The image builder obtains an installation seed from the host's
`/dev/urandom`. Each password update derives a new salt, and record writes
are serialized; the storage backend supplies the filesystem transaction
mechanism (native undo journal on ext2, xv6 log on the legacy backend).

An ordinary account runs with its own UID, primary GID and up to 16
supplementary numeric GIDs. The kernel checks these against inode permissions. Home directories start at
mode 0700 and the root-owned shared directory `/tmp` starts at 1777.
Ordinary users cannot adopt unrelated UIDs or GIDs or create device nodes.
The SDK distinguishes real, effective and saved IDs; existing raw native
commands retain effective-ID reporting. Mixed identities are not accepted
by doas. See [Stability Update 4](stability-update-4.md) for the transition
rules and compatibility details.
See [permissions](history/v0.2.md#permissions) for group access and default modes.

Anyone who can modify the backing image from the host can bypass guest
permissions. Protect access to the emulator, the console during first
boot, and the backing images.

SHA-256 is adapted from Brad Conte's public-domain implementation.
[Source](https://github.com/B-Con/crypto-algorithms)

## Restricted doas

The policy at `/etc/doas.conf` is deny by default. Only root may maintain
it, and the kernel rejects symbolic links and paths writable by non-root
users. An ordinary user must authenticate at the physical foreground
console. The kernel checks the password against the protected database
and commits the credential transition with a new static ELF program.
The new process starts in `/` with a fixed environment, umask 077, reset
signal state and only descriptors 0 through 2 inherited.

For example, as root, put this line in `/etc/doas.conf`:

```text
permit alice cmd /bin/id args
```

After signing in as alice at the console, `doas /bin/id` should ask for
alice's password and execute `id` as root. The `args` keyword with no
following arguments restricts the rule to an empty argument list.

Policies accept `permit` or `deny`, a username or `:numeric_gid`, optional
`as root`, and optionally `cmd` with an absolute path and `args` with exact
literal arguments. Omitting `cmd` permits or denies every trusted command. The last matching rule wins. Invalid syntax fails closed.
Without `args`, all arguments to the selected command are allowed.
Granting `permit alice as root` gives alice full root command access.
Do not grant this to an untrusted account. The installer offers this
explicit choice for the first user; it is off by default. Existing
command-specific rules retain their restrictions. `doas -s` requests the
trusted `/bin/pksh` executable with no arguments.

Commands may be absolute paths or bare names searched in `/bin`, `/usr/bin`
and `/usr/X11/bin`, in that order. The caller's PATH is never consulted.
The kernel still verifies ownership, permissions and the static ELF image.
The package commands are native launchers and can be authorized directly
(e.g. `doas pkg_add hello`). They invoke only their fixed root-owned internal
scripts; arbitrary privileged scripts are not supported. An unprivileged
`login` invocation is rejected; exit the current shell to return to the
privileged login prompt.
`poweroff` and `/bin/poweroff` resolve to `/bin/halt`, the native shutdown
program; a rule naming either path applies to the same executable. Other
symbolic links are not followed by the elevated execution path. To permit
only shutdown and reboot, use:

```text
permit alice cmd /bin/halt args
permit alice cmd /bin/reboot args
```

Then `doas poweroff` or `doas reboot` authenticates and executes the allowed
program. The explicit `-u root` option is accepted; other target users
are not supported.

This is a Project9-specific interface, not an OpenBSD doas port. There is
no `nopass`, persist, arbitrary target user, quoting syntax, setuid binary
or named group database. The privilege boundary requires guest testing
and independent review before use with sensitive data.

## Local desktop sessions

The console login session can start X11 without `doas`. Raw display and
input nodes stay root-owned; the kernel grants their owner permissions to
members of the console login session. Detached descendants are terminated
before the next login prompt. Raw input queues are cleared when graphics
mode changes and do not collect text-console keystrokes. The X11 socket
is private to its owning UID in a root-owned sticky directory. This is a
single-seat design, not an independently audited multi-seat security model.
