# Build diagnostics

The supplied development build log contained 340 compiler warnings. The
cleanup addresses the reported diagnostics in the native tree and imported
components without introducing a global warning suppression. Existing compiler
flags remain in use. Intentionally unused declarations in configuration-specific
upstream paths are annotated locally; functional diagnostics are addressed by
correcting types, bounds, initialization, error paths or inconsistent annotations.
Among the affected components are Berkeley DB, nvi, TinyX, Xlib, xterm, FVWM,
Fontconfig and Window Maker.

## Verification

A fresh source-only build with GCC 14.2.0 on an x86-64 Linux host completed
with zero compiler warning or error diagnostics:

```sh
make -j4 build/i386/xv6.img build/i386/rootfs
```

This builds the native i386 kernel and boot image, links the base system and
its desktop applications, and assembles the root filesystem tree. The full
release image could not be generated in this environment because e2fsprogs
image utilities were unavailable. QEMU and physical hardware runtime tests
were not performed on the cleaned tree. An arm64 cross-build and full release
build remain to be checked by the maintainer.

The following host regression targets completed successfully:

```sh
make check-nvi check-xsession check-windowmaker-expat check-pksh \
  check-pksh-tilde check-chmod check-boot-root check-ext2-buffer \
  check-new-userland check-native-journal check-pax
python3 tools/windowmaker-startup-test.py
python3 tools/windowmaker-polish-test.py
python3 tools/windowmaker-session-test.py
python3 tools/boot-memory-test.py
```

The storage regressions cover simulated interrupted writes and journal replay;
archive extraction verifies the base and SDK manifests and rejects unsupported
links. These are host tests, not certification of the complete guest system.

For subsequent revisions use a fresh source tree and save the build log
outside the source distribution. Investigate any warnings from the actual
compiler and configuration rather than hiding them. Run `make release` and
boot a disposable image before publishing an installation image.
