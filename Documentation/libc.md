<!-- Project9 contributions are under ISC. See LICENSE for scope and upstream terms. -->

# Project9 libc with NetBSD sources

`make` builds an i386 SDK in `build/i386/sdk`. It contains `libc.a`,
`libm.a`, the public headers, `crt0.o`, and the linker script. Build an
application with the same GCC and binutils prefix used to build Project9.

```sh
make
gcc -m32 -march=i486 -ffreestanding -fno-pie -fno-stack-protector \
    -ffunction-sections -fdata-sections -Ibuild/i386/sdk/include \
    -c hello.c -o hello.o
ld -m elf_i386 -N -s --gc-sections -T build/i386/sdk/user.ld -o hello \
    build/i386/sdk/crt0.o hello.o build/i386/sdk/libc.a
```

`libc.a` includes the math routines for compatibility with the earlier
SDK. You can also pass `build/i386/sdk/libm.a` before `build/i386/sdk/libc.a`.
Strip guest executables before staging them. An individual file in the
legacy xv6 filesystem can hold up to 70 KiB. The ext2 profile supports
much larger executables and uses a 64 MiB release limit per executable.

## Sources

The port uses the supplied NetBSD snapshot
`f3f4e88ca399c55d8464a3d615f116f9496a526f`. Imported source lives in
`usr/libc/vendor/netbsd`. The original notices accompany that source
and are collected in [NetBSD-LICENSES.txt](NetBSD-LICENSES.txt).

| Area | Implementation |
| --- | --- |
| Strings and sorting | NetBSD string and memory routines, `qsort`, `qsort_r`, `strtol` and `strtoul` |
| Streams | NetBSD buffering, stream creation, seeking, character and block I/O |
| Regex | NetBSD POSIX basic and extended regex with C-locale character classes |
| Numbers | NetBSD gdtoa for `strtod` and decimal digits in the Project9 `printf` formatter |
| Time | NetBSD `strftime` and `asctime` with Project9 UTC calendar conversion |
| Math | NetBSD fdlibm trigonometry and i387 assembly for selected routines |

The four adapted upstream files are `stdio/flags.c`, `stdio/fdopen.c`,
`stdio/makebuf.c`, and `time/strftime.c`. They use Project9's available
open flags and time range. The stream API supports the usual
`r`, `w`, `a`, `+`, `b`, and `x` modes. The SDK compiler sees its
own headers and the GCC intrinsic headers. Compatibility headers supply
the NetBSD compiler macros, C locale, and single-threaded stream hooks.

## i386 kernel ABI

`usr/libc/crt0.S` reads argc, argv and envp, initializes environ, and
calls main. Returning from main runs registered exit handlers and
flushes open output streams before invoking the kernel exit syscall.
`usr/lib/setjmp.S` supplies setjmp and longjmp for the same ABI.

The assembly gateway in `usr/lib/usys.S` passes the syscall number in
EAX and uses `int $0x40`. The kernel reads syscall arguments from the
i386 user stack. C wrappers convert negative results into public return
values and errno. Legacy calls that return a bare `-1` use a
wrapper-specific errno.

`<sys/syscall.h>` exposes the kernel's syscall numbers.
`<project9/p9records.h>` supplies the fixed i386 stat, statx and directory
records used by the kernel and SDK. Public `stat` and `readdir`
translate these records into the application-facing structures.
`termios.h`, `fcntl.h`, and the errno numbers come from shared native
headers.

The runtime targets static i386 applications with the C locale and UTC
calendar time. Time uses the signed 32-bit Project9 ABI. The allocator
uses sbrk. mmap provides anonymous, private file and framebuffer mappings.
The SDK also exposes local stream sockets, poll, select and openpty.
See the [desktop guide](desktop.md) for the supported kernel interfaces.

## Interrupted system calls

Stability Update 11 adds `SA_RESTART` to SDK `sigaction()`. The kernel
restarts interrupted pipe reads and writes that transferred no bytes, and
blocking `waitpid()` calls. Without this flag they report `EINTR`.
Successful and partial I/O results are never replayed. Timed waits,
`poll()`, `select()`, `sigsuspend()`, device and socket operations are not
covered by automatic restart in this increment. The original legacy
`signal()` and SDK `signal()` defaults remain unchanged. See
[Stability Update 11](stability-update-11.md) for the ABI and limitations.

## Run the guest tests

On the host, run

```sh
make SDK_TEST=1
qemu-system-i386 -m 512 -serial mon:stdio \
  -drive file=build/i386/libc-install.img,format=raw
```

The test disk has its own root password. Set it on the first boot, sign
in as root, and run

```sh
libctest
netbsdtest
```

Expect `LIBC TESTS PASSED` and `NETBSD LIBC TESTS PASSED`. The first
suite checks the existing kernel and libc interfaces, including the
framebuffer. The second checks the imported routines, including regex
captures, decimal rounding, leap dates and text formatting. Use the
default QEMU display device for the framebuffer check.

Stability Update 2 adds `RLIMIT_NPROC`. On the disposable ext2 SDK test
image, run `libctest nproc` as root for the UID quota and inheritance test,
and `libctest inodepool` for 288 simultaneous distinct open files. See
[Stability Update 2](stability-update-2.md) for the limits and test prerequisites.
The Update 2 errno hotfix preserves `EPERM` for denied hard-limit increases
with `setrlimit`; the generic libc translator otherwise treats a raw -1
as a legacy unspecified error. `EINVAL` and `EFAULT` remain distinct.

Stability Update 3 distinguishes invalid signal arguments (`EINVAL`),
nonexistent targets (`ESRCH`) and denied operations (`EPERM`) in the
`send_signal` ABI and the libc `kill` wrapper. The original one-argument
kill syscall retains its legacy return convention. `sigpending(NULL)`
returns `EFAULT`. The process still has one saved signal frame; nested
handlers and `SA_RESTART` are not implemented. A caught stop signal
pending during another handler no longer triggers a default stop when
that handler enters an interruptible sleep. `libctest` now covers
pending masks, suspend mask restoration, permission errors and this
deferred-delivery case.

Stability Update 4 adds separate real, effective and saved UID/GID APIs.
The new SDK requires the Update 4 kernel. See [Stability Update 4](stability-update-4.md)
for ABI details, `access()` semantics and the `libctest credentials` test.

The SDK includes `statvfs` and `fstatvfs` for mounted ext2 volumes, and
`getpwnam`, `getpwuid` and their reentrant variants. The account lookup
returns public account fields only; password hashes and salts remain private.

The Revision 10 socket ABI adds AF_INET SOCK_DGRAM with bind, connect,
sendto, recvfrom, connected read/write, poll/select and SO_BROADCAST.
UDP payloads are limited to 1472 bytes with eight simultaneous UDP
sockets and two queued packets per socket. `inet_pton`, `inet_ntop`,
`gethostbyname` and `getaddrinfo` support IPv4. The latter accepts
numeric service ports; DNS uses UDP A lookups and CNAME following.
External TCP, IPv6 and fragmented IP packets are not implemented.

Revision 16 imports 35 additional routines from the supplied NetBSD
source archive. The SDK includes wide string and memory operations,
bounded substring searches, bsearch, div, ldiv and labs. Wide string
comparisons use relational comparisons with the native wchar_t type to
avoid integer overflow; ffs uses the i386 compiler bit scan operation.
These additions do not implement multibyte locale support or replace
Project9 kernel syscall wrappers. The upstream licenses remain in the
SDK and base system. The actual oksh port still requires further kernel
and POSIX interfaces.

Stability Update 5 exposes `pledge(const char *, const char *)` through
`<unistd.h>` and syscall 126. See [pledge](pledge.md) for the supported
promises and error semantics. The native `libctest pledge` mode checks
restriction inheritance and the full `libctest` suite includes it.

Stability Update 6 adds `inet` and `unix` promises to the same ABI. The
`libctest netpledge` mode checks family restrictions, pathname requirements
and retained socket descriptor I/O. See [pledge](pledge.md) for limitations.

Stability Update 7 hardens pathname resolution and stages poll/select,
clock, signal-mask and supplementary group records using checked copies.
The SDK test image includes `libctest pathhardening` and `libctest
pollsnapshot`; the complete suite runs both. See [Update 7](stability-update-7.md)
for path limits, trailing slash semantics and testing limitations.
