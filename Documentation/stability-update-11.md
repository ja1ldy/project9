<!-- Project9 contributions are under ISC. See LICENSE for scope and upstream terms. -->

# Stability Update 11: interrupted system calls

This AI-assisted increment builds on Update 10. It fixes the generic error
from interrupted blocking pipe reads and adds a limited, kernel-driven
implementation of `SA_RESTART`. It does not change the boot, filesystem
format, graphics or reboot implementation.

## ABI and semantics

The new native syscall `sigaction2` (128) has the same five arguments as
`sigactionx` (64): signal, handler, trampoline, mask and optional previous
mask pointer. Bit 31 of the mask word conveys `P9_SA_RESTART`; it is not a
signal number. The public SDK `struct sigaction` layout is unchanged and
its `sa_flags` supports `SA_RESTART` (1). Unknown public flags are rejected
before entering the kernel. The original raw syscall remains available,
ignores the new flag bit and returns only the old signal mask. A new SDK
must be paired with the new kernel; old SDK binaries can still use syscall
64. The original SDK `signal()` and legacy `signal()` defaults are unchanged.

The flag is stored alongside the per-signal handler mask; it is masked out
when constructing the actual blocked signal mask. Fork inherits the flag
alongside caught dispositions. Exec resets caught handlers and their masks
and flags. Root credential reset clears these fields as before. The new
syscall is classified under the `stdio` promise, including when unveil is
active. Unknown syscall numbers remain denied by default.

## Restart behavior

`read()` and `write()` on ordinary pipe descriptors and blocking `waitpid()`
are restartable when they return `-P9_EINTR` without transferring bytes or
consuming a child event. Nonblocking `waitpid(WNOHANG)` returns zero when
matching children exist but no event is available. A positive partial write
is returned as a byte count, even with `SA_RESTART`. Empty nonblocking pipe
reads continue to return `EAGAIN`; EOF and broken pipe behavior is unchanged.

The syscall dispatcher marks only these audited interrupted operations as
restart candidates. Signal delivery checks the delivered handler's flag and
validates the saved user `int $0x40` instruction with `copyin()`. It changes
only the kernel-owned saved signal frame's instruction pointer and syscall
number. Normal signal return resumes at the original interrupt instruction,
so the repeated call passes through normal argument and sandbox checks. No
restart occurs for an invalid instruction, an unflagged handler, an active
handler or a suspended signal-mask wait. No permanent per-process allocation
or additional process structure field is needed.

The restart scope deliberately excludes sockets, terminal and other devices,
legacy raw wait, sleep, poll, select, sigsuspend and other syscalls until
those interruption and partial-progress paths have been audited. The
implementation is not full POSIX signal compliance. Nested caught handlers,
additional sigaction flags, full job control and further oksh integration
remain future work. Existing `unveil()` and ASLR limitations are unchanged.

## Verification

Run `make check-signal-restart`. The host tests exercise actual pipe read and
write logic with an injected interrupted wait, including EOF, nonblocking
behavior, partial write counts and lock release. They also test the restart
eligibility matrix, saved-frame instruction validation, failed copies,
partial results and pledge gates. Sixteen existing host regression targets
passed, both EXT2 and legacy kernel/BTX images compiled, and the SDK native
`libctest` executable linked. Bootstrap memory budget passed for both builds
(1217/1212 available pages, 508 required respectively).

Run `libctest sigrestart` inside Project9 on the SDK image. It checks flags
and fork inheritance, alarm-interrupted pipe reads with and without restart,
restarted waitpid, non-restarted poll, partial pipe writes and exec reset of
caught signal dispositions. The full `libctest` suite includes this test.
These native tests were compiled but not executed in the development
environment. QEMU and e2fsprogs were unavailable; full release generation,
guest execution and physical SL510 testing remain unverified.
