# application compatibility

0.11d builds all 35 selected pksh 7.9 translation units against project9 headers and links a static amd64 executable. `make native-pksh` installs it as `/bin/ksh` in the staging root. `make rootfs-pksh` builds a disposable ufs1 image; `make run-pksh` boots it with the existing bootstrap `/bin/sh`. `make smoke-pksh` and `make smoke-pksh-ahci` exercise the native shell and application interfaces. runtime verification is required before making ksh the default.

- native account database readers for `/etc/passwd` and `/etc/group`. credentials remain uid/gid 0; requests to change identity fail. no login or privilege separation yet
- uid, gid, link count, block count and on-disk timestamps in stat. this changes the stat ABI; rebuild all native applications
- read-only ufs1/ext2 symlink inspection and bounded resolution for stat, read-only open, access and exec. no symlink creation, writable link traversal or full chdir-through-links support
- cmos rtc in utc, second precision. localtime uses utc; no timezone database
- resource accounting measures elapsed scheduled time including syscall time, assigned to ru_utime; no separate kernel time. limits are fixed and nonmutable
- unbuffered FILE streams, seeking, pushback, formatting and EOF/error state. no general buffered stdio or floating point format support yet
- flock on regular open file descriptions, umask inherited across fork and exec, exclusive temporary file creation using optional hardware entropy. getentropy fails if rdrand is unavailable; no weak fallback. temp file creation only in experimental writable /tmp
- 16 regular open file objects, 24 local socket endpoints, 8 pending connections per listener, 4096-byte socket receive queues, 32 descriptors per process. pty endpoints share socket resources
- readv/writev are sequential libc wrappers, return partial transfers, no atomic vector writes. x transport regression uses /tmp/.X11-unix/X0 but does not implement the x11 protocol
- session-aware /dev/tty reopens the controlling pty slave in read/write mode; no /dev/pts nodes yet
- 24 argv and 24 env entries, 127 bytes per entry, aggregate initial stack limited to one page

full-block ufs1 allocation, secure persistent history on normal roots, here-document temporary-file semantics, nested signals, full job control, additional libm and native xbase/xlib remain incomplete. no linux ABI or host runtime is used by native ksh.

0.11d.1 preserves the terminal bell on serial output and consumes it silently on the local console. invalid line editing no longer draws a question mark or advances the cursor.
