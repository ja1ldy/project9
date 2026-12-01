<!-- Project9 contributions are under ISC. See LICENSE for scope and upstream terms. -->

# Regular-file object sandbox

Syscall 127 implements an intentionally limited `unveil(path, permissions)`
API. It is **not a complete OpenBSD unveil port**. There are eight inline
rules per process. Existing regular files can be authorized for `r`, `x`,
or `rx`. Empty permissions revoke an object's authority before locking.
Unsupported permissions (including `w` and `c`), directories and devices
are rejected. `unveil(NULL, NULL)` locks the policy; it also activates an
empty deny policy if called before adding rules. The first successful rule
activates syscall restrictions. Configuration can add other objects until
locking, so finish configuration before processing untrusted input. Existing
rule masks cannot be widened. Fork and successful exec inherit a locked
snapshot. A failed exec leaves the original state unchanged. No removal or
reset operation bypasses a locked policy, including for root.

The resolver returns a referenced inode and normal filesystem authorization
still applies. Registration pins that exact in-memory inode under its lock;
checking open, stat, access and exec occurs under the lock on the final
resolved inode. The cache cannot recycle the pinned inode while references
remain. Fork duplicates references; exit releases each in a filesystem
transaction. Hard links and resolved symlinks to an allowed inode can reach
the same object; a renamed object retains its authority, and a replacement
inode at the original name does not acquire it. Symlink objects themselves
are not authorized. The policy follows object identity, not names or directory
subtrees, and is not a general filesystem namespace concealment mechanism.
Names, timing, content modifications by other processes, and pre-existing
file descriptors are outside its guarantees.

The syscall dispatcher applies an additional fail-closed gate when unveiled.
Only read-only open, read metadata, read/execute access, explicitly authorized
exec, fork/wait, and selected descriptor/runtime operations are available.
Namespace mutation, chdir, privilege elevation, network socket creation,
network management, device opens, ioctl, new shared mappings, disk and reboot
operations are denied. Existing descriptors (including devices, directories,
sockets and writable files) and existing mappings retain their authority.
Close unwanted descriptors and drop privileges before restricting an
application. Core dump generation is suppressed. Pledge restrictions are
intersected, not replaced; rpath is required for configuring unveil after
pledge. Unknown syscalls remain denied.

`libctest unveil` exercises allowed/denied opens, metadata, aliases, dot-dot,
symlinks, replacement during a live sandbox, locking, fork, exec, and the
empty locked policy. `make check-exec-security` checks the policy and reference
lifetimes with mocked inodes, as well as compiler and layout regressions.
Physical guest execution and independent security review are required before
making stronger security claims. Directory subtree semantics, create/write
permissions and compatibility with full OpenBSD unveil remain future work.
