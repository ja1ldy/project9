# Milestone 3a — first native userspace execution

This is an experimental bootstrap of the amd64 process ABI. It does not yet
provide a general process manager, persistent init, shell or disk filesystem.
All new code is original Project9 code; no xv6 code was imported.

## Changes

- User code/data GDT descriptors, dedicated guarded privilege-transition stack,
  and a DPL3 interrupt gate at vector 128.
- Separate CR3 root with private low user page tables; existing kernel mappings
  remain supervisor-only. A bounded 2 MiB user window begins at 0x40000000.
- Static ELF64 ET_EXEC loading, strict header/table/segment validation, file
  bounds, page alignment, nonoverlap, executable entry and W^X checks.
- Private physical pages for text, data and a two-page NX stack; zero-filled
  BSS, unmapped stack guard, temporary loader mappings removed before entry.
- Explicit register initialization at ring-3 entry; FPU/SIMD disabled for this
  experiment because there is no user FPU context yet.
- Experimental int 0x80 ABI: rax = 0 exit(status in rdi), 1 getpid(),
  2 write(fd in rdi, buffer in rsi, count in rdx). Return value in rax;
  negative errno on failure. Only stdout/stderr and 1024-byte writes supported.
- Validate every page in a write buffer; reject unsupported calls and fds.
- User exceptions terminate the test process and resume the kernel. NMI,
  double fault and machine check remain fatal. No arbitrary executable input
  is supported; the only program is the embedded build-time regression ELF.
- Reclaim every allocated user physical page on exit or failed loading.
- Host ELF tests and extended QEMU serial markers.

## Verification

`make -j4 check` tests the ELF parser and retains all M2b regressions.
`make smoke` requires QEMU and checks actual guest output. Expected markers:

    user: ELF64 executable, 2 load segments, separate address space
    user0: hello from native ELF64 ring 3
    user: ring 3, write, getpid, exit, errno, BSS and stack passed
    user: invalid instruction terminated process; kernel resumed
    user: address space destroyed; all physical pages released
    milestone 3a complete; kernel halted (no persistent userland)

Guest runtime has not been verified for this release. The ring-3 test requires
NX and is skipped on CPUs lacking it. The user ABI is provisional; there is
one BSP-only test process, no timer-driven scheduling or timeout, no signals,
no real PID allocation, no FPU save/restore, no credentials or disk exec.
Do not run untrusted programs. APs remain idle, and kernel page tables and
memory ownership remain bounded bootstrap infrastructure. The BIOS loader
still has a 60 KiB raw kernel window and the kernel BSS must end below 0x70000.
