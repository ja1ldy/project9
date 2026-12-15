# nvi2 2.2.2 on Project9

The native i386 editor builds against Project9 libc, curses and Berkeley DB 1.85. The ext2 release installs nvi as `/usr/bin/nvi`, with `vi`, `ex` and `view` symbolic links. The previous editor remains available as `/usr/bin/neatvi`. Use disposable files for editor regression tests before editing system configuration.

## build and test

From the source directory, run:

```
make check-nvi
make -j4 nvi
make -j4
make release
```

`check-nvi` builds a host executable with the imported database and editor sources, the host libc and Linux ncurses 6 runtime. It verifies ex substitution, deletion, undo and saves, exclusive lock conflicts, visual editing at 80 by 24 and 85 by 32, terminal restoration, view write protection and preserved recovery after killing the editor. `HOST_NVI_LIBS` can override the host library link flags. It does not run the native executable or exercise native kernel syscalls.

Inside Project9, create a disposable file and try `vi /tmp/edit-test`, `ex /tmp/edit-test`, `view /tmp/edit-test`, and `nvi -r`. Use `:wq` to save and exit or `:q!` to discard. `LINES=24 COLUMNS=80 vi /tmp/edit-test` can match an external serial terminal. Use `neatvi` if the new editor has problems.

## port scope

The port uses byte-oriented editing and English messages. Unicode wide-character editing, translated catalogs, shell user-name completion, xterm title discovery and recovery email are not enabled. Recovery data is stored in a private `.vi.recover` directory in the user's account home, not a shared writable directory. The local recovery directory must be owned by the user and inaccessible to other users. Existing upstream `vi.1` documents features beyond this port.

New versioned stat syscalls return ext2 modification times without changing the old kernel record layout. The native SDK adds `st_mtime`; its static clients must be rebuilt with the new header. Times have one-second resolution. The editor uses nonblocking exclusive advisory locks tied to the open file description, including duplicate descriptors. These locks do not stop other programs which ignore them. Zero-length descriptor truncation is implemented for the editor's save path; arbitrary nonzero ftruncate, shared or blocking flock and general writev are not implemented. Writes check the lock and snapshot the editor buffer before truncation, but ordinary vi saves still modify the existing file in place; keep backups of important files.

The DB port rejects named record databases that would need unsupported in-place writeback. The editor uses separate backing databases. The host tests exercise this configuration. Real guest recovery and syscall behavior still need runtime validation. See the build diagnostics document for remaining compiler warnings.

The nvi and DB license notices, including the original historical advertising clauses in Berkeley DB, are included in the release. The University of California rescinded that clause for its own copyrighted code; review all upstream terms before redistribution.
