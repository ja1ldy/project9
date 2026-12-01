<!-- Project9 contributions are under ISC. See LICENSE for scope and upstream terms. -->

# Stability Update 12: boot options and kernel logging

This AI-assisted increment is based on Update 11. It adds a bounded boot
option parser, a validated BIOS loader-to-kernel option record, console
severity filtering and a root-only retained kernel log. It keeps the
existing BTX loader, filesystem formats, reset sequence and default SMP
behavior. Update 11 runtime results were not supplied before this work.

## Boot options

At the loader prompt, `boot`, `live`, `ram`, `text` and `textram` accept
`smp=off`, `quiet`, `verbose`, `debug` or `loglevel=0` through `loglevel=7`.
Only one verbosity option is allowed and duplicate `smp=off` is rejected.
Unknown or conflicting options and overlong prompt lines do not start the
kernel. The numeric menu and commands without options use the defaults.
The options are not persisted. The appended 12-byte option record at
handoff offset 140 has its own magic, flags and level; invalid records use
defaults. Rebuild loader and kernel together. The existing handoff fields,
including the VGA text flag at offset 136, retain their offsets.

The kernel discovers processors as before, keeps the bootstrap processor
first and reduces the configured processor count to one for `smp=off`
before starting secondary processors. Interrupt routing is retained. The
option is for diagnosis, not a mitigation. Default SMP is unchanged.

## Kernel log

`cprintf()` messages are retained as severity 6 (info); `klogprintf()`
accepts levels 0 through 7. The default console threshold is 6, `quiet`
sets 4, and `verbose` and `debug` set 7. Debug additionally reports CPUID
signature and feature words when CPUID is available. Legacy diagnostics are
not fully classified; some existing warnings still have level 6. Use the
default or verbose mode while diagnosing failures. The filter applies to
kernel console output after initialization, not loader progress or user
terminal writes. Panic output bypasses normal log retention and forces
console output so that the ring is not modified without its lock.

The 8192-byte static circular buffer retains all normal kernel diagnostic
levels independently of the console threshold. Each line begins with the
32-bit tick counter and the severity of its first character. Ticks are
100 Hz after timer startup, zero before it and may wrap. Old bytes are
overwritten; the first line in a wrapped snapshot may be incomplete.
Non-printable bytes other than newline and tab are replaced with `?` in
the retained text. No user console writes or keystrokes are captured.
No credentials, random seed material or canary values are newly logged.
Existing diagnostic addresses and process names may be present. This is
not a general-purpose secret redactor or persistent audit log.

The new native syscall `klogread` (129) accepts a writable 8192-byte user
buffer and its exact size. Only effective UID zero is authorized. Pledge
and unveil deny this syscall even for root. The existing argument range
validation rejects device and inaccessible pages. Copying takes place
under the console lock, using checked `copyout()` on up to two contiguous
ring spans. The returned byte count is not NUL-terminated and reading does
not clear the ring. The native `/bin/dmesg` utility writes the returned
bytes, handling short writes. Its manual and executable are in the base
release manifest. No public SDK wrapper is introduced in this increment.

## Verification

`make check-boot-logging` passed the parser, handoff, ring and mocked syscall
permission tests. Seventeen existing host targets also passed:
`check-signal-restart`, `check-exec-security`, `check-sandbox`,
`check-resource`, `check-kstack`, `check-reboot`, `check-boot-root`,
`check-usb-storage`, `check-random`, `check-ipv4`, `check-native-journal`,
`check-ext2-buffer`, `check-pksh`, `check-pksh-tilde`, `check-re`,
`check-fb-render` and `check-doas-policy`. Both filesystem kernel and BTX
images compiled. The native `dmesg` and SDK `libctest` binaries linked.
The linked bootstrap budget passed with 1215 pages for EXT2 and 1209 for
the legacy filesystem, against 508 needed for maximum mappings.

Native tests (`libctest klog`) check snapshot output, null and short
buffers, nonroot denial and denial under pledge and unveil. These were
compiled but not executed. Boot default mode, `boot smp=off debug`,
`boot quiet` and conflicting/invalid options should be tested in QEMU;
then repeat on the SL510. QEMU and e2fsprogs were unavailable locally, so
native execution and complete release generation remain unverified.

Root device/type selection, read-only root, single-user boot, console
selection, bootloader poweroff, panic timeout and CPU vulnerability
mitigations remain unimplemented. No mitigation toggles are exposed.
