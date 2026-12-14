# signals and job control

signals are queued per process and delivered at the bsp scheduler boundary. caught
signals save registers and fx state in supervisor memory. the libc return
trampoline restores this context without an executable user stack. signal masks,
sigsuspend, alarm and sigsetjmp/siglongjmp are available. fork inherits dispositions
and masks but not pending signals or alarms. exec resets caught dispositions.

kill supports a process or process group, including group zero. pid 1 is protected.
waitpid supports a specific child, all children, or a child process group, with
stop and continue reports. sigchld is generated on exit and stop. ptys may be
assigned to a session leader using tiocsctty. tcgetpgrp and tcsetpgrp manage the
foreground group. isig input sends sigint, sigquit or sigtstp to that group.
window size changes send sigwinch. background reads on the controlling terminal
send sigttin. the bootstrap console remains raw by default.

this is an experimental subset of posix signals. nested caught handlers, full
orphan group semantics, background write policy, synchronous fault handlers,
full session hangup, kill(-1), realtime signals and siginfo are not implemented.
compatibility run waits defer ordinary signal handling until the child exits.
sigsuspend inside a handler is rejected. standard signal numbers are native abi.

fcntl supports descriptor flags, duplication from a minimum fd and close on exec.
the per-process limit is 32 descriptors. socket nonblocking mode is retained;
nonblocking pipes and regular file status flag mutation are not yet implemented.

# native libc and pksh

crt0.o supports a conventional main and initializes environ. libc includes c locale
character classification, integer conversion, integer snprintf/printf, string and
path helpers, getopt, environment operations, dirent, qsort and jump routines.
stdio does not yet implement file streams or floating-point formatting. libm.a
contains sqrt, fabs, copysign, trunc, floor, ceil and fmod for amd64. the rand
function is deterministic and must not be used for security.

make check-pksh tests the existing oksh 7.9 fork on the host only.
make check-pksh-native compiles the actual source files using native project9
headers and freestanding compiler headers, not the host libc. it reports incomplete
modules and intentionally fails if compilation or static linking fails. it does
not install a host binary as /bin/ksh. the current source probe compiles 22 of 35
units; native pksh is not yet linked. root-tree still installs the bootstrap shell.
remaining prerequisites include accounts and credentials, stat fields and links,
realtime clock, resource usage and limits, file streams and secure temporary files.

make smoke-signal and make smoke-signal-ahci run signal and libc guest tests in
addition to the terminal and platform regression suites.
