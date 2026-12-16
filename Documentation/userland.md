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

both run p9-fdtest p9-proctest and p9-libctest

procguest checks fork isolation exec rollback wait pipe eof timer preemption and device access

## libc and shell

libc provides a private 32 kib arena with malloc free calloc realloc and basic strings and character io

standard header names expose the implemented subset only

one two command pipeline is supported using fork execve and waitpid

separate operators with spaces such as echo hello | cat

input redirection reads existing files and output redirection is limited to console tty and null devices

regular output redirection requires file truncation and is not implemented

## limits

experimental kernel and libc not a complete posix implementation

normal filesystems remain read only

see storage.md for experimental ufs1 overwrites

secondary processors remain idle

blocking syscalls yield and retry rather than sleep on wait queues

no user accounts signal handlers job control or native pksh yet

poweroff supports fixed system io acpi s5 with a static dsdt package

reboot supports acpi system io reset and firmware indicated keyboard controller reset

other acpi power models and dynamic aml methods are not implemented

halt stops the processor and shutdown supports immediate shutdown only

use disposable qemu images

## rc

installed normal boot runs `/bin/ksh /etc/rc start` before the shell

set `rc_services` in `/etc/rc.conf` or `/etc/rc.conf.local` to list services in startup order

service scripts in `/etc/rc.d` receive start stop restart or status

shutdown runs stop in reverse order and cancels the power operation on failure

`rcctl` invokes individual services

this is a minimal rc system without a service supervisor or logging daemon

## additional utilities

yes head wc tee basename dirname printenv and sleep are native commands

head supports line and byte counts wc supports line word and byte counts tee supports append

cp copies regular files without the old 1024 byte size restriction but still requires a new destination
