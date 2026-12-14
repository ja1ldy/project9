# userland

make root-tree builds a unix directory tree in build/root

make rootfs creates a ufs1 image from that tree

normal boot loads /bin/sh from the root disk

commands are separate static elf64 files under /bin and are loaded by the kernel from disk

cd remains a shell builtin because it changes the shell working directory

ctrl d leaves the shell and there is no help or exit builtin

## implementation

- synchronous child execution with saved parent address spaces
- initial stack with argc argv envp and a null auxiliary vector
- shared file offsets for duplicated and inherited descriptors
- working directory and relative paths
- basic csi cursor positioning and erase operations
- arrow keys home end and single line history

## limits

this is not native pksh or a posix process model yet

one process runs at a time with up to four suspended parents

static elf64 executables up to 32 kib with at most 32 mapped pages

no fork execve waitpid pipes signals dynamic linker or file writes yet

no complete vt100 emulation or device nodes yet

/usr/libexec/p9-fdtest is a guest regression program used by make smoke-root and make smoke-ahci

make smoke without a root disk tests the recovery shell only
