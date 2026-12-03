<!-- Project9 contributions are under ISC. See LICENSE for scope and upstream terms. -->

# Process syscall restrictions

Project9 provides a small, opt-in, OpenBSD-inspired `pledge` system call. It
is not an OpenBSD port or an independently reviewed sandbox. Unpledged
programs retain the original syscall behavior.

```c
#include <unistd.h>

if (pledge("stdio rpath", NULL) < 0)
    return 1;
/* open the input files */
if (pledge("stdio", NULL) < 0)
    return 1;
/* operate on already open descriptors */
```

`pledge(promises, execpromises)` installs a per-process bitmask. Whitespace
separates promise names (space and tab); an empty string means no promises.
Each argument is bounded to 128 bytes including the terminating NUL. An
unknown name produces `EINVAL`; an unreadable or unterminated bounded
argument produces `EFAULT`. A failed request does not modify the policy.
The SDK translates an attempted widening to `EPERM`. The kernel denies a
known disallowed syscall with `EACCES`, rather than the OpenBSD default
process termination behavior. Older libc wrappers may have different error
conventions; raw negative results remain available through the native ABI.

The first non-null current set activates filtering. Thereafter, only subsets
of the current set are permitted, even for root. A non-null exec set must be a
subset of both the current set and the previous exec set. A null argument
preserves the corresponding set, with the exec set intersected with the
current set after every reduction. `pledge(NULL, NULL)` does nothing; a
first call with only an exec set is rejected. Fork inherits both masks.
Successful exec intersects the current mask with the saved exec mask;
failed exec leaves both unchanged. Neither exec nor credential changes can
clear the active policy. Exit, signal return and pledge itself remain
available even with an empty set. Unknown syscall numbers return `ENOSYS`.

## Supported promises

| Name | Operations |
| --- | --- |
| `stdio` | Read/write/seek/close/duplicate inherited or opened descriptors, descriptor status, pipe, select/poll, ordinary private memory mappings, allocator, clock, own IDs, signal masks/handlers and self-directed signals, random bytes/status, resource-limit queries, umask and FIONREAD |
| `rpath` | Read-only ordinary file opens, path metadata, readlink, access, chdir and getcwd |
| `wpath` | Write-only ordinary file opens, chmod, fchmod and file truncation |
| `cpath` | Create flag on open, mkdir, unlink, rmdir, symlink and rename |
| `proc` | Fork, wait, process group and session operations, signals to other processes subject to ordinary permission checks, resource-limit changes |
| `exec` | Native exec and execve, including existing interpreter handling |
| `id` | UID/GID and supplementary group changes, subject to credential checks |
| `tty` | Legacy terminal controls and whitelisted terminal ioctls |
| `inet` | IPv4 TCP/UDP socket operations and read-only IPv4 configuration |
| `unix` | Unix-domain stream socket operations |

Combined operations require all relevant promises: read/write opens require
`rpath wpath`, creation requires `cpath` plus the corresponding access mode,
hard links require `rpath cpath`, chown requires `id wpath`, and job-control
syscalls require `proc tty`. Typical programs should include `stdio` for
runtime operations. This table is a summary of the actual allowlist in
`kernel/pledge.c`; other syscall numbers have no permission by default.

No promise permits opening new device nodes, opening PTYs,
raw network configuration, shared framebuffer mmap, arbitrary ioctls,
account administration, doas elevation, disk installation or system reboot.
Random generation is allowed with `stdio`, but seed injection and hardware
seed requests are not. New and unclassified syscalls are denied until
explicitly reviewed. Core dumps are suppressed for pledged processes.

## Limits and security assumptions

Pledge restricts syscall operations, not individual filesystem objects.
Ordinary filesystem and credential checks are still applied. Already open
file descriptors, sockets, and previously established mappings retain their
existing authority (including inherited device descriptors). Do not pass
privileged descriptors, raw devices, or writable privileged mappings into
an untrusted sandbox. Close them and drop credentials before processing
untrusted input. `proc`, `id`, `wpath`, `cpath` and `exec` deliberately grant
substantial authority and should only be requested when needed. This is not
an isolation boundary against all other processes running with the same
credentials.

Socket creation checks the requested family; subsequent explicit socket
operations check the actual descriptor family, including inherited and
duplicated descriptors. IPv4 and Unix-domain sockets are not interchangeable.
Unix socket bind additionally needs `cpath` (it creates a filesystem entry);
Unix connect needs `rpath` (it looks up the socket path). The existing inode
permission checks also apply. `inet` permits read-only `IP4_GET`, `IP4_GET_EM`
and `IP4_GET_RE`, not network
configuration changes, raw echo/traceroute syscalls, or raw device access.
Both stream and datagram send/receive syscalls require their corresponding
family promise. Ordinary `read` and `write` with `stdio` continue to work on
already connected sockets after the family promise is surrendered. Retained
sockets therefore remain a deliberate capability; close them if no network
access should remain. Network promises do not restrict hosts or ports.

`dns` and other unimplemented OpenBSD promises are rejected, not silently
ignored. The current resolver can use `stdio inet rpath`; a DNS-only promise
requires a separate restriction on destinations and UDP descriptor authority.
The separate [unveil object sandbox](unveil.md) supports existing regular files
with read and execute permissions; directory and mutation rules are not yet
supported. Pledge and unveil gates intersect. Both policies remain unaudited.
Compiler stack checks and partial address randomization are described in
[Update 10](stability-update-10.md). Neither sandbox provides NX or general
exploit protection.

The `yes`, `echo`, `basename` and `dirname` utilities opt into `stdio`
because they only use their existing standard descriptors. Other applications are unchanged; each needs its own
promise audit before enabling restrictions. There is no global sandbox
switch. The original shell, installer and X11 session remain unpledged.

## ABI and tests

Syscall 126 is appended to the existing i386 syscall table; no prior number
changes. Policy state is stored in the existing dynamically allocated process
record. No new per-process allocation is required. `make check-sandbox`
checks the parser, irreversible transitions, argument gates and default
policy. The SDK test image provides `libctest pledge` for real syscall,
fork, exec and file-operation tests. `libctest netpledge` exercises actual
IPv4 and Unix-domain connections, inherited descriptors and promise reduction.
`libctest` also runs both sandbox checks. No syscall number or on-disk format
changes are needed for the new promise bits.
