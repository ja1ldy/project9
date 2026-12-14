# Project9/amd64 0.6.2 — console polish

Independent amd64 development kernel, continuing the runtime-verified M3b
bootstrap. No old i386/xv6 code, RockFS, pledge or unveil has been imported.
This is a development disk, not an installer or a production release.

## Build and test

On Debian amd64: `make -j4 check`. On Debian arm64 (Raspberry Pi 5):

```sh
make TOOLPREFIX=x86_64-linux-gnu- -j4 check
qemu-system-x86_64 -machine pc -accel tcg -cpu qemu64 -m 512 -smp 2 \
    -drive file=build/project9.img,format=raw,snapshot=on \
    -serial stdio -no-reboot -no-shutdown
```

Use `make smoke` after building to test the serial markers automatically.
The BIOS boot menu is on VGA; the default kernel console uses VBE graphics with 10x20 bitmap cells when available. Option 4 selects VGA text. Serial output starts in the kernel. Run `make check-pksh` to test the supplied oksh-derived fork on the host. Native `/bin/ksh` requires further POSIX support.
The framebuffer uses a full-cell inverted block cursor. Two blank lines separate the kernel log from the shell banner.
The interactive prompt is `# ` (bootstrap console; no account system yet). Type `help` to list builtins, and `exit` to
release the shell address space and halt. `make smoke` sends commands over serial.
The boot now includes an actual page write/read/zero/free test and waits for
three real legacy PIT interrupts, exercises dynamic mappings and cooperative
contexts, then attempts LAPIC timer delivery and secondary CPU startup, then exercises an embedded ELF64 program in ring 3 and launches a separately linked C bootstrap shell. Do not write this
image to physical media. Use only disposable QEMU disk images.

## What's new

See [console polish notes](Documentation/m4a-consolepolish.md), [console repair notes](Documentation/m4a-consolefix.md) and [the previous release notes](Documentation/m4a-console.md) for the changes, limits and
validation checklist. The [amd64 roadmap](Documentation/amd64.md) preserves
our longer-term plans for native userland, ext2, rc.d, the line-based installer,
amd64 packages and TinyX-derived xbase. The M1 boot ABI is retained.
