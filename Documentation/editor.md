# curses and nvi

native-curses builds the OpenBSD curses 6.4 sources from the legacy project9 archive as a static amd64 library. root-tree installs libcurses.a, its headers, the original license, vt100 and xterm terminfo entries and a native terminal test. run smoke-curses or smoke-curses-ahci for guest verification.

native-nvi-objects is an experimental compilation target for the genuine nvi2 2.2.2 sources, Berkeley DB 1.85 and the retained NetBSD regex sources. it is not part of the default build or installed as vi. the current native ABI does not yet provide all of the editor dependencies. general writable file growth and recovery are not supported by the normal read-only desktop root. do not use this port to edit important files until native linking, file operations and terminal tests pass.

both imported trees retain upstream source notices. the original i386 build recipes are preserved for reference; amd64-build.mk is the active build recipe.
