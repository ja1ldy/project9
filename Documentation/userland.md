# userland

make root-tree builds the directory tree in build/root

make rootfs creates a ufs1 image

normal boot loads /sbin/init as pid 1

init starts /bin/sh using fork execve and waitpid

commands are static elf64 programs under /bin and /sbin

ctrl d leaves the shell

## process model

- eight process slots with private copied user pages
- round robin scheduling on the bootstrap processor
- local apic timer preemption with legacy pit fallback
- fork execve waitpid getppid and yield
- shared open file offsets and inherited descriptors
- four bounded pipes with 512 byte buffers
- kill supports signal 0 sigkill and sigterm
- devfs provides null zero console and tty
- libc.a provides initial syscall wrappers in p9libc.h

## tests

make smoke-root tests ata

make smoke-ahci tests sata

both run p9-fdtest and p9-proctest

procguest checks fork isolation exec rollback wait pipe eof timer preemption and device access

## limits

experimental kernel and libc not a complete posix implementation

filesystems remain read only

secondary processors remain idle

blocking syscalls yield and retry rather than sleep on wait queues

no user accounts signal handlers job control pipe syntax or native pksh yet

poweroff and reboot are limited to recognized qemu acpi platforms

halt stops the processor and shutdown supports immediate shutdown only

use disposable qemu images
