# M3b — interactive bootstrap userland

M3a was tested by the maintainer under QEMU on Debian arm64. The new release
keeps that ring-3 test and then loads a separate ELF64 executable linked from
original C and assembly. This is not pksh, a POSIX shell, a login, or /sbin/init.
No disk writes, filesystem, credentials, network services or package install
are implemented here. The existing BIOS loading window is retained.

## Changes

- Separate native shell ELF, independently validated by the existing loader.
- Minimal C runtime entry and syscall wrappers, decimal/string output helpers.
- Five additional provisional syscalls: read, uptime, meminfo, isatty, bootmode.
- Writable-page checking for copyout, including rejecting read-only text.
- Polled COM1 RX with CR/LF normalization and legacy PS/2 set-1 keyboard input
  (US layout, shift, caps, control; assumes firmware configured translation).
- VGA backspace handling and userland bounded line editing, Ctrl-C, Ctrl-D.
- Bounded whitespace tokenizer with overflow rejection; eight shell builtins.
- Actual managed-memory and elapsed-clock queries, boot flag and PID display.
- Shell exit releases physical pages and checks allocator accounting.
- Host mock-syscall shell tests, separate ELF validation, interactive smoke test.

## Testing

`make check` builds both ELF64 programs and runs host regression tests. The
native amd64 context-switch host test is skipped on arm64 as before. `make
smoke` runs QEMU, waits for the prompt, sends commands, and checks output and
cleanup. Manual commands: help, uname -m, echo hello, uptime, free, pid,
bootmode, exit. Use QEMU snapshot mode. For a single-user test select option 2
in the VGA boot menu, then enter bootmode at the shell prompt.

## Limitations

Both normal and single-user modes run the same bootstrap shell. One user
process executes at a time on the BSP; APs are idle. There is no preemption,
FPU context, real TTY subsystem, filesystem, fork/exec/wait, permissions or
persistent process table. The shell PID is a fixed bootstrap identifier;
console file descriptors are fixed. Read polls until one byte arrives and
consumes CPU while waiting; it does not provide terminal job control. UART
and keyboard input are hardware-dependent. No security audit or physical
hardware certification. No xv6 code or RockFS, pledge or unveil was imported.
