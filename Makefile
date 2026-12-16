HOST_ARCH := $(shell uname -m)
TOOLPREFIX ?= $(if $(filter x86_64 amd64,$(HOST_ARCH)),,x86_64-linux-gnu-)
CC := $(TOOLPREFIX)gcc
LD := $(TOOLPREFIX)ld
OBJCOPY := $(TOOLPREFIX)objcopy
NM := $(TOOLPREFIX)nm
HOSTCC ?= cc
PYTHON ?= python3
BUILD := build
ROOTFS_VERSION ?= 2
INSTALL_FS_VERSION ?= 2
INSTALL_ROOT_MIB ?= 64
BUILD_DATE ?= $(shell date -u '+%a %b %d %H:%M:%S UTC %Y')
CFLAGS := -std=c11 -O2 -g -Wall -Wextra -Werror -ffreestanding -fno-pie -fno-pic -fno-stack-protector -m64 -mno-red-zone -mgeneral-regs-only -mcmodel=small -Iinclude -DBUILD_DATE='"$(BUILD_DATE)"'
ASFLAGS := -m64 -g -ffreestanding -fno-pie -fno-pic
OBJS := $(addprefix $(BUILD)/,arch/amd64/entry.o arch/amd64/trap.o arch/amd64/idt.o arch/amd64/vm.o arch/amd64/tss.o arch/amd64/irq.o arch/amd64/apic.o arch/amd64/ap.o arch/amd64/switch.o drivers/input/ps2.o drivers/input/decode.o drivers/block/ata.o drivers/block/ahci.o drivers/block/block.o drivers/block/partition.o fs/ufs/ufs1.o fs/ufs/meta.o fs/ext2/ext2.o fs/devfs/devfs.o fs/vfs.o fs/mount.o kernel/storage.o kernel/rtc.o kernel/main.o kernel/console.o drivers/graphics/fb.o drivers/graphics/fb_mode.o drivers/graphics/display.o drivers/graphics/gm45.o kernel/memory.o drivers/bus/pci.o kernel/pmm.o kernel/acpi.o drivers/power/acpi.o kernel/acpi_parse.o kernel/vm_policy.o kernel/smp.o kernel/thread.o arch/amd64/user.o kernel/user.o kernel/ttyline.o kernel/elf_user.o user/embed.o)
.PHONY: all check clean run smoke check-thread
all: $(BUILD)/project9.img
$(BUILD)/%.o: %.c include/p9.h include/user.h include/syscall.h include/fb.h include/storage.h include/term.h include/devfs.h include/mount.h include/display.h include/input.h include/p9tty.h include/ttyline.h include/p9signal.h
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c $< -o $@
$(BUILD)/%.o: %.S
	@mkdir -p $(@D)
	$(CC) $(ASFLAGS) -c $< -o $@
$(BUILD)/boot.o: boot/boot.S
	@mkdir -p $(@D)
	$(CC) -m32 -c $< -o $@
$(BUILD)/boot.bin: $(BUILD)/boot.o
	$(LD) -m elf_i386 -Ttext 0x7c00 --oformat binary -o $@ $<
$(BUILD)/kernel.elf: $(OBJS) arch/amd64/kernel.ld
	$(LD) -m elf_x86_64 -nostdlib -T arch/amd64/kernel.ld -o $@ $(OBJS)
$(BUILD)/kernel.bin: $(BUILD)/kernel.elf
	$(OBJCOPY) -O binary $< $@
$(BUILD)/project9.img: $(BUILD)/boot.bin $(BUILD)/kernel.bin tools/mkimage.py
	$(PYTHON) tools/mkimage.py $^ $@
$(BUILD)/memory-test: tests/memory.c kernel/memory.c include/p9.h
	@mkdir -p $(@D)
	$(HOSTCC) -std=c11 -O2 -Wall -Wextra -Werror -Iinclude tests/memory.c kernel/memory.c -o $@
$(BUILD)/core-test: tests/core.c kernel/pmm.c kernel/acpi_parse.c include/p9.h
	@mkdir -p $(@D)
	$(HOSTCC) -std=c11 -O2 -Wall -Wextra -Werror -Iinclude tests/core.c kernel/pmm.c kernel/acpi_parse.c -o $@
$(BUILD)/m2b-test: tests/m2b.c kernel/vm_policy.c kernel/acpi_parse.c include/p9.h
	@mkdir -p $(@D)
	$(HOSTCC) -std=c11 -O2 -Wall -Wextra -Werror -Iinclude tests/m2b.c kernel/vm_policy.c kernel/acpi_parse.c -o $@
check-thread:
	@if [ "$$(uname -m)" = x86_64 ]; then \
	  mkdir -p $(BUILD); \
	  $(HOSTCC) -std=c11 -O2 -Wall -Wextra -Werror -mno-red-zone -Iinclude tests/thread.c kernel/thread.c arch/amd64/switch.S -o $(BUILD)/thread-test && $(BUILD)/thread-test; \
	else echo 'thread: native amd64 host required; covered by guest smoke test'; fi
$(BUILD)/user/init.elf: $(BUILD)/user/init.o user/user.ld
	$(LD) -m elf_x86_64 -s -nostdlib -T user/user.ld -o $@ $<
$(BUILD)/user/%.o: user/%.c user/sh.h include/syscall.h
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c $< -o $@
$(BUILD)/user/shell.elf: $(addprefix $(BUILD)/user/,crt.o shell.o lib.o strings.o) user/user.ld
	$(LD) -m elf_x86_64 -s -nostdlib -T user/user.ld -o $@ $(filter %.o,$^)
$(BUILD)/user/embed.o: user/embed.S $(BUILD)/user/init.elf $(BUILD)/user/shell.elf
	$(CC) $(ASFLAGS) -c $< -o $@
$(BUILD)/elf-test: tests/elf.c kernel/elf_user.c include/user.h
	@mkdir -p $(@D)
	$(HOSTCC) -std=c11 -O2 -Wall -Wextra -Werror -Iinclude tests/elf.c kernel/elf_user.c -o $@
$(BUILD)/shell-test: tests/shell.c user/shell.c user/strings.c user/sh.h include/syscall.h
	@mkdir -p $(@D)
	$(HOSTCC) -std=c11 -O2 -Wall -Wextra -Werror -Iinclude tests/shell.c user/shell.c user/strings.c -o $@
check: all $(BUILD)/shell-test $(BUILD)/elf-test $(BUILD)/memory-test $(BUILD)/core-test $(BUILD)/m2b-test check-thread
	$(BUILD)/elf-test $(BUILD)/user/init.elf
	$(BUILD)/elf-test $(BUILD)/user/shell.elf
	$(BUILD)/shell-test
	$(BUILD)/fb-test
	$(BUILD)/memory-test
	$(BUILD)/core-test
	$(BUILD)/m2b-test
	NM=$(NM) $(PYTHON) tests/layout.py $(BUILD)
	@for f in $(ROOT_COMMANDS) $(BUILD)/root/usr/libexec/p9-fdtest $(BUILD)/root/usr/libexec/p9-proctest $(BUILD)/root/usr/libexec/p9-libctest $(BUILD)/root/usr/libexec/p9-writetest $(BUILD)/root/usr/libexec/p9-metatest $(BUILD)/root/usr/libexec/p9-fsalloctest $(BUILD)/root/usr/libexec/p9-platformtest $(BUILD)/root/usr/libexec/p9-terminaltest $(BUILD)/root/usr/libexec/p9-signaltest $(BUILD)/root/usr/libexec/p9-compattest $(BUILD)/root/usr/libexec/p9-applicationtest $(BUILD)/root/usr/libexec/p9-pkshtest $(addprefix $(BUILD)/root/sbin/,init halt reboot poweroff shutdown); do $(BUILD)/elf-test $$f || exit 1; done
run: all rootfs
	qemu-system-x86_64 -m 512 -smp 2 -drive file=$(BUILD)/project9.img,format=raw,if=ide,index=0,snapshot=on -drive file=$(BUILD)/rootfs.img,format=raw,if=ide,index=1,snapshot=on -serial stdio
smoke: all
	$(PYTHON) tests/smoke.py $(BUILD)/project9.img
clean:
	rm -rf $(BUILD)

$(BUILD)/drivers/graphics/fb.o: drivers/graphics/font10x20.h

.PHONY: check-pksh
check-pksh:
	@mkdir -p $(BUILD)
	rm -rf $(BUILD)/pksh-host
	cp -R usr/bin/pksh $(BUILD)/pksh-host
	cd $(BUILD)/pksh-host && sh configure --cc=$(HOSTCC) --enable-ksh --bindir=/bin --mandir=/usr/share/man --disable-curses
	$(MAKE) -C $(BUILD)/pksh-host
	$(PYTHON) tests/pksh.py $(BUILD)/pksh-host/ksh

$(BUILD)/fb-test: tests/fb.c drivers/graphics/fb.c drivers/graphics/fb_mode.c drivers/graphics/font10x20.h include/fb.h include/p9.h include/term.h
	@mkdir -p $(@D)
	$(HOSTCC) -std=c11 -O2 -Wall -Wextra -Werror -DP9_FB_TEST -Iinclude tests/fb.c drivers/graphics/fb.c drivers/graphics/fb_mode.c -o $@
.PHONY: check-vt100
check-vt100: $(BUILD)/fb-test
	$(BUILD)/fb-test
check: $(BUILD)/fb-test

STORAGE_SRC = drivers/block/block.c drivers/block/partition.c fs/ufs/ufs1.c fs/ufs/meta.c fs/ext2/ext2.c fs/vfs.c fs/mount.c
$(BUILD)/storage-test: tests/storage.c $(STORAGE_SRC) include/storage.h include/term.h
	@mkdir -p $(@D)
	$(HOSTCC) -std=c11 -O2 -Wall -Wextra -Werror -Iinclude tests/storage.c $(STORAGE_SRC) -o $@
.PHONY: check-storage
check-storage: $(BUILD)/storage-test
	$(BUILD)/storage-test
check: check-storage

BASE_COMMANDS = rcctl dmesg stat cat ls pwd uname echo env uptime free pid bootmode clear true false ps kill sync df chmod mv truncate cp rm touch mkdir rmdir
EXTRA_COMMANDS = yes head wc tee basename dirname printenv sleep printf tail sort uniq grep fgrep tr cmp tty stty ln
ROOT_COMMANDS = $(addprefix $(BUILD)/root/bin/,$(BASE_COMMANDS) $(EXTRA_COMMANDS))
$(BUILD)/extra.o: usr/bin/base/extra.c $(wildcard lib/libc/include/*.h)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -Ilib/libc/include -fno-builtin -c $< -o $@
$(addprefix $(BUILD)/root/bin/,$(EXTRA_COMMANDS)): $(BUILD)/extra.o $(BUILD)/root/usr/lib/crt0.o $(BUILD)/root/usr/lib/libc.a $(BUILD)/elf-test user/user.ld
	@mkdir -p $(@D)
	$(LD) -m elf_x86_64 -s -nostdlib -T user/user.ld -o $@ $(BUILD)/root/usr/lib/crt0.o $(BUILD)/extra.o $(BUILD)/root/usr/lib/libc.a
	$(BUILD)/elf-test $@
$(BUILD)/kernel/console.o $(BUILD)/kernel/user.o: include/kmsg.h
$(BUILD)/root/bin/dmesg: usr/bin/base/dmesg.c $(BUILD)/user/crt.o $(BUILD)/user/lib.o $(BUILD)/user/strings.o user/user.ld include/kmsg.h include/syscall.h
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c $< -o $(BUILD)/user/cmd-dmesg.o
	$(LD) -m elf_x86_64 -s -nostdlib -T user/user.ld -o $@ $(BUILD)/user/crt.o $(BUILD)/user/cmd-dmesg.o $(BUILD)/user/lib.o $(BUILD)/user/strings.o
$(BUILD)/root/bin/%: usr/bin/base/main.c user/rc.h $(BUILD)/user/crt.o $(BUILD)/user/lib.o $(BUILD)/user/strings.o user/user.ld
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -DP9_COMMAND='"$*"' -c $< -o $(BUILD)/user/cmd-$*.o
	$(LD) -m elf_x86_64 -s -nostdlib -T user/user.ld -o $@ $(BUILD)/user/crt.o $(BUILD)/user/cmd-$*.o $(BUILD)/user/lib.o $(BUILD)/user/strings.o
.PHONY: root-tree rootfs
root-tree: $(ROOT_COMMANDS) $(BUILD)/user/shell.elf $(BUILD)/root/sbin/init $(addprefix $(BUILD)/root/sbin/,halt reboot poweroff shutdown)
	mkdir -p $(addprefix $(BUILD)/root/,bin dev etc home root sbin tmp usr/bin usr/lib usr/share var)
	cp $(BUILD)/user/shell.elf $(BUILD)/root/bin/sh
	chmod 755 $(BUILD)/root/bin/*
	chmod 1777 $(BUILD)/root/tmp
	printf 'hello\n' > $(BUILD)/root/hello
	cp -a rootfs/etc/. $(BUILD)/root/etc/
	chmod 755 $(BUILD)/root/etc/rc
	printf 'project9\n' > $(BUILD)/root/etc/hostname
	printf 'root:*:0:0:root:/root:/bin/ksh\n' > $(BUILD)/root/etc/passwd
	printf 'wheel:*:0:root\n' > $(BUILD)/root/etc/group
	ln -sfn hello $(BUILD)/root/hello-link
rootfs: root-tree
	makefs -t ffs -f 64 -o version=$(ROOTFS_VERSION),bsize=8192,fsize=1024 -s 32m $(BUILD)/rootfs.img $(BUILD)/root
check: root-tree

.PHONY: smoke-root smoke-ahci
smoke-root: all rootfs
	P9_ROOT_IMAGE=$(BUILD)/rootfs.img $(PYTHON) tests/smoke.py $(BUILD)/project9.img
smoke-ahci: all rootfs
	P9_AHCI=1 P9_ROOT_IMAGE=$(BUILD)/rootfs.img $(PYTHON) tests/smoke.py $(BUILD)/project9.img

$(BUILD)/root/usr/libexec/p9-fdtest: tests/fdguest.c $(BUILD)/user/crt.o $(BUILD)/user/lib.o $(BUILD)/user/strings.o user/user.ld
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c $< -o $(BUILD)/user/fdguest.o
	$(LD) -m elf_x86_64 -s -nostdlib -T user/user.ld -o $@ $(BUILD)/user/crt.o $(BUILD)/user/fdguest.o $(BUILD)/user/lib.o $(BUILD)/user/strings.o
root-tree: $(BUILD)/root/usr/libexec/p9-fdtest

$(BUILD)/root/sbin/init: sbin/init/main.c user/rc.h $(BUILD)/user/crt.o $(BUILD)/user/lib.o $(BUILD)/user/strings.o user/user.ld
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c $< -o $(BUILD)/user/sbin-init.o
	$(LD) -m elf_x86_64 -s -nostdlib -T user/user.ld -o $@ $(BUILD)/user/crt.o $(BUILD)/user/sbin-init.o $(BUILD)/user/lib.o $(BUILD)/user/strings.o
$(BUILD)/root/sbin/%: usr/bin/base/main.c user/rc.h $(BUILD)/user/crt.o $(BUILD)/user/lib.o $(BUILD)/user/strings.o user/user.ld
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -DP9_COMMAND='"$*"' -c $< -o $(BUILD)/user/cmd-$*.o
	$(LD) -m elf_x86_64 -s -nostdlib -T user/user.ld -o $@ $(BUILD)/user/crt.o $(BUILD)/user/cmd-$*.o $(BUILD)/user/lib.o $(BUILD)/user/strings.o

AR := $(TOOLPREFIX)ar
$(BUILD)/lib/libc.o: lib/libc/syscalls.c lib/libc/include/p9libc.h lib/libc/include/p9display.h lib/libc/include/sys/mman.h lib/libc/include/time.h lib/libc/include/sys/socket.h lib/libc/include/poll.h lib/libc/include/sys/select.h include/display.h include/syscall.h include/p9tty.h lib/libc/include/termios.h lib/libc/include/pty.h lib/libc/include/sys/ioctl.h include/p9signal.h lib/libc/include/signal.h
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -Ilib/libc/include -c $< -o $@
$(BUILD)/lib/%.o: lib/libc/%.c $(wildcard lib/libc/include/*.h lib/libc/include/sys/*.h)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -fno-builtin -Ilib/libc/include -c $< -o $@
$(BUILD)/root/usr/lib/libc.a: $(BUILD)/lib/libc.o $(addprefix $(BUILD)/lib/,alloc.o string.o stdio.o ctype.o convert.o env.o dirent.o getopt.o setjmp.o format.o misc.o path.o accounts.o resource.o streams.o vector.o calendar.o scan.o exec.o)
	@mkdir -p $(@D)
	$(AR) rcs $@ $^
$(BUILD)/root/usr/libexec/p9-proctest: tests/procguest.c $(BUILD)/root/usr/lib/libc.a $(BUILD)/user/crt.o $(BUILD)/user/lib.o $(BUILD)/user/strings.o user/user.ld
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -Ilib/libc/include -c $< -o $(BUILD)/user/procguest.o
	$(LD) -m elf_x86_64 -s -nostdlib -T user/user.ld -o $@ $(BUILD)/user/crt.o $(BUILD)/user/procguest.o $(BUILD)/user/lib.o $(BUILD)/user/strings.o $(BUILD)/root/usr/lib/libc.a
root-tree: $(BUILD)/root/usr/libexec/p9-proctest
$(BUILD)/root/usr/include/p9libc.h: lib/libc/include/p9libc.h
	@mkdir -p $(@D)
	cp $< $@
LIBC_HEADERS = $(wildcard lib/libc/include/*.h lib/libc/include/sys/*.h)
$(BUILD)/root/usr/include/%.h: lib/libc/include/%.h
	@mkdir -p $(@D)
	cp $< $@
root-tree: $(patsubst lib/libc/include/%,$(BUILD)/root/usr/include/%,$(LIBC_HEADERS))
$(BUILD)/devfs-test: tests/devfs.c fs/devfs/devfs.c drivers/block/block.c drivers/block/partition.c include/devfs.h
	@mkdir -p $(@D)
	$(HOSTCC) -std=c11 -O2 -Wall -Wextra -Werror -Iinclude tests/devfs.c fs/devfs/devfs.c drivers/block/block.c drivers/block/partition.c -o $@
.PHONY: check-devfs
check-devfs: $(BUILD)/devfs-test
	$(BUILD)/devfs-test
check: check-devfs

$(BUILD)/root/usr/libexec/p9-libctest: tests/libcguest.c $(BUILD)/root/usr/lib/libc.a $(BUILD)/user/crt.o user/user.ld
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -fno-builtin -Ilib/libc/include -c $< -o $(BUILD)/user/libcguest.o
	$(LD) -m elf_x86_64 -s -nostdlib -T user/user.ld -o $@ $(BUILD)/user/crt.o $(BUILD)/user/libcguest.o $(BUILD)/root/usr/lib/libc.a
$(BUILD)/root/usr/libexec/p9-writetest: tests/writeguest.c $(BUILD)/root/usr/lib/libc.a $(BUILD)/user/crt.o user/user.ld
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -fno-builtin -Ilib/libc/include -c $< -o $(BUILD)/user/writeguest.o
	$(LD) -m elf_x86_64 -s -nostdlib -T user/user.ld -o $@ $(BUILD)/user/crt.o $(BUILD)/user/writeguest.o $(BUILD)/root/usr/lib/libc.a
root-tree: $(BUILD)/root/usr/libexec/p9-libctest $(BUILD)/root/usr/libexec/p9-writetest

.PHONY: rootfs-rw smoke-write smoke-write-ahci
rootfs-rw: root-tree
	rm -rf $(BUILD)/root-rw
	cp -a $(BUILD)/root $(BUILD)/root-rw
	printf 'p9-rw\n' > $(BUILD)/root-rw/.p9-rw
	printf 'hello\n' > $(BUILD)/root-rw/tmp/write-test
	makefs -t ffs -f 64 -o version=1,bsize=8192,fsize=1024 -s 32m $(BUILD)/rootfs-rw.img $(BUILD)/root-rw
smoke-write: all rootfs-rw $(BUILD)/storage-test
	P9_ROOT_IMAGE=$(BUILD)/rootfs-rw.img P9_WRITE_TEST=1 $(PYTHON) tests/smoke.py $(BUILD)/project9.img
	$(BUILD)/storage-test $(BUILD)/rootfs-rw.img /tmp/write-test hXYZo
smoke-write-ahci: all rootfs-rw $(BUILD)/storage-test
	P9_AHCI=1 P9_ROOT_IMAGE=$(BUILD)/rootfs-rw.img P9_WRITE_TEST=1 $(PYTHON) tests/smoke.py $(BUILD)/project9.img
	$(BUILD)/storage-test $(BUILD)/rootfs-rw.img /tmp/write-test hXYZo

$(BUILD)/alloc-host.o: lib/libc/alloc.c lib/libc/include/p9libc.h
	@mkdir -p $(@D)
	$(HOSTCC) -std=c11 -O2 -Wall -Wextra -Werror -fno-builtin -iquote lib/libc/include -Dmalloc=p9_malloc -Dcalloc=p9_calloc -Drealloc=p9_realloc -Dfree=p9_free -Derrno=p9_errno -c $< -o $@
$(BUILD)/alloc-test: tests/alloc.c $(BUILD)/alloc-host.o
	$(HOSTCC) -std=c11 -O2 -Wall -Wextra -Werror $^ -o $@
.PHONY: check-alloc
check-alloc: $(BUILD)/alloc-test
	$(BUILD)/alloc-test
check: check-alloc

$(BUILD)/root/usr/libexec/p9-metatest: tests/metaguest.c $(BUILD)/root/usr/lib/libc.a $(BUILD)/user/crt.o user/user.ld
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -fno-builtin -Ilib/libc/include -c $< -o $(BUILD)/user/metaguest.o
	$(LD) -m elf_x86_64 -s -nostdlib -T user/user.ld -o $@ $(BUILD)/user/crt.o $(BUILD)/user/metaguest.o $(BUILD)/root/usr/lib/libc.a
root-tree: $(BUILD)/root/usr/libexec/p9-metatest

.PHONY: rootfs-meta smoke-meta smoke-meta-ahci run-meta
rootfs-meta: root-tree
	rm -rf $(BUILD)/root-rw
	cp -a $(BUILD)/root $(BUILD)/root-rw
	printf 'p9-rw\n' > $(BUILD)/root-rw/.p9-rw
	printf 'meta1\n' > $(BUILD)/root-rw/.p9-meta
	printf 'hello\n' > $(BUILD)/root-rw/tmp/write-test
	printf 'hello\n' > $(BUILD)/root-rw/tmp/meta-file
	makefs -t ffs -f 64 -o version=1,bsize=8192,fsize=1024 -s 32m $(BUILD)/rootfs-rw.img $(BUILD)/root-rw
smoke-meta smoke-meta-ahci: all rootfs-meta $(BUILD)/storage-test
	$(BUILD)/storage-test --audit $(BUILD)/rootfs-rw.img > $(BUILD)/meta-before.txt
	cat $(BUILD)/meta-before.txt
	P9_AHCI=$(if $(filter smoke-meta-ahci,$@),1,0) P9_ROOT_IMAGE=$(BUILD)/rootfs-rw.img P9_WRITE_TEST=1 P9_META_TEST=1 $(PYTHON) tests/smoke.py $(BUILD)/project9.img
	$(BUILD)/storage-test --meta $(BUILD)/rootfs-rw.img
	$(BUILD)/storage-test --audit $(BUILD)/rootfs-rw.img > $(BUILD)/meta-after.txt
	cmp $(BUILD)/meta-before.txt $(BUILD)/meta-after.txt
	@echo 'persistent allocation counts unchanged PASS'
run-meta: all rootfs-meta
	qemu-system-x86_64 -m 512 -smp 2 -drive file=$(BUILD)/project9.img,format=raw,if=ide,index=0,snapshot=on -drive file=$(BUILD)/rootfs-rw.img,format=raw,if=ide,index=1,snapshot=on -serial stdio

$(BUILD)/root/usr/libexec/p9-fsalloctest: tests/fsallocguest.c $(BUILD)/root/usr/lib/libc.a $(BUILD)/user/crt.o user/user.ld
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -fno-builtin -Ilib/libc/include -c $< -o $(BUILD)/user/fsallocguest.o
	$(LD) -m elf_x86_64 -s -nostdlib -T user/user.ld -o $@ $(BUILD)/user/crt.o $(BUILD)/user/fsallocguest.o $(BUILD)/root/usr/lib/libc.a
root-tree: $(BUILD)/root/usr/libexec/p9-fsalloctest
.PHONY: rootfs-alloc smoke-alloc smoke-alloc-ahci run-alloc
rootfs-alloc: root-tree
	rm -rf $(BUILD)/root-rw
	cp -a $(BUILD)/root $(BUILD)/root-rw
	printf 'p9-rw\n' > $(BUILD)/root-rw/.p9-rw
	printf 'meta1\n' > $(BUILD)/root-rw/.p9-meta
	printf 'alloc\n' > $(BUILD)/root-rw/.p9-alloc
	printf 'hello\n' > $(BUILD)/root-rw/tmp/write-test
	makefs -t ffs -f 128 -o version=1,bsize=8192,fsize=1024 -s 32m $(BUILD)/rootfs-rw.img $(BUILD)/root-rw
smoke-alloc smoke-alloc-ahci: all rootfs-alloc $(BUILD)/storage-test
	$(BUILD)/storage-test --audit $(BUILD)/rootfs-rw.img > $(BUILD)/alloc-before.txt
	cat $(BUILD)/alloc-before.txt
	P9_AHCI=$(if $(filter smoke-alloc-ahci,$@),1,0) P9_ROOT_IMAGE=$(BUILD)/rootfs-rw.img P9_WRITE_TEST=1 P9_FSALLOC_TEST=1 $(PYTHON) tests/smoke.py $(BUILD)/project9.img
	$(BUILD)/storage-test --fsalloc $(BUILD)/rootfs-rw.img
	$(BUILD)/storage-test --audit $(BUILD)/rootfs-rw.img > $(BUILD)/alloc-after.txt
	$(PYTHON) tests/fsalloc-counts.py $(BUILD)/alloc-before.txt $(BUILD)/alloc-after.txt
run-alloc: all rootfs-alloc
	qemu-system-x86_64 -m 512 -smp 2 -drive file=$(BUILD)/project9.img,format=raw,if=ide,index=0,snapshot=on -drive file=$(BUILD)/rootfs-rw.img,format=raw,if=ide,index=1,snapshot=on -serial stdio

$(BUILD)/root/usr/include/display.h: include/display.h
	@mkdir -p $(@D)
	cp $< $@
root-tree: $(BUILD)/root/usr/include/display.h
$(BUILD)/input-test: tests/input.c drivers/input/decode.c include/input.h include/display.h
	@mkdir -p $(@D)
	$(HOSTCC) -std=c11 -O2 -Wall -Wextra -Werror -Iinclude tests/input.c drivers/input/decode.c -o $@
.PHONY: check-input
check-input: $(BUILD)/input-test
	$(BUILD)/input-test
check: check-input
$(BUILD)/root/usr/libexec/p9-displaytest: tests/displayguest.c $(BUILD)/root/usr/lib/libc.a $(BUILD)/user/crt.o user/user.ld
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -fno-builtin -Ilib/libc/include -c $< -o $(BUILD)/user/displayguest.o
	$(LD) -m elf_x86_64 -s -nostdlib -T user/user.ld -o $@ $(BUILD)/user/crt.o $(BUILD)/user/displayguest.o $(BUILD)/root/usr/lib/libc.a
root-tree: $(BUILD)/root/usr/libexec/p9-displaytest
.PHONY: smoke-display
smoke-display: all rootfs
	P9_REQUIRE_FB=1 P9_DISPLAY_TEST=1 P9_ROOT_IMAGE=$(BUILD)/rootfs.img $(PYTHON) tests/smoke.py $(BUILD)/project9.img
$(BUILD)/root/bin/fbdemo: usr/bin/fbdemo/main.c $(BUILD)/root/usr/lib/libc.a $(BUILD)/user/crt.o user/user.ld
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -fno-builtin -Ilib/libc/include -c $< -o $(BUILD)/user/fbdemo.o
	$(LD) -m elf_x86_64 -s -nostdlib -T user/user.ld -o $@ $(BUILD)/user/crt.o $(BUILD)/user/fbdemo.o $(BUILD)/root/usr/lib/libc.a
root-tree: $(BUILD)/root/bin/fbdemo

$(BUILD)/root/usr/libexec/p9-platformtest: tests/platformguest.c $(BUILD)/root/usr/lib/libc.a $(BUILD)/user/crt.o user/user.ld
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -fno-builtin -Ilib/libc/include -c $< -o $(BUILD)/user/platformguest.o
	$(LD) -m elf_x86_64 -s -nostdlib -T user/user.ld -o $@ $(BUILD)/user/crt.o $(BUILD)/user/platformguest.o $(BUILD)/root/usr/lib/libc.a
root-tree: $(BUILD)/root/usr/libexec/p9-platformtest
.PHONY: smoke-platform smoke-platform-ahci
smoke-platform: all rootfs
	P9_PLATFORM_TEST=1 P9_ROOT_IMAGE=$(BUILD)/rootfs.img python3 tests/smoke.py $(BUILD)/project9.img
smoke-platform-ahci: all rootfs
	P9_PLATFORM_TEST=1 P9_AHCI=1 P9_ROOT_IMAGE=$(BUILD)/rootfs.img python3 tests/smoke.py $(BUILD)/project9.img

$(BUILD)/root/usr/include/p9tty.h: include/p9tty.h
	@mkdir -p $(@D)
	cp $< $@
root-tree: $(BUILD)/root/usr/include/p9tty.h

$(BUILD)/ttyline-test: tests/ttyline.c kernel/ttyline.c include/ttyline.h include/p9tty.h
	@mkdir -p $(@D)
	$(HOSTCC) -std=c11 -O2 -Wall -Wextra -Werror -Iinclude tests/ttyline.c kernel/ttyline.c -o $@
.PHONY: check-ttyline
check-ttyline: $(BUILD)/ttyline-test
	$(BUILD)/ttyline-test
check: check-ttyline
$(BUILD)/root/usr/libexec/p9-terminaltest: tests/terminalguest.c $(BUILD)/root/usr/lib/libc.a $(BUILD)/user/crt.o user/user.ld
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -fno-builtin -Ilib/libc/include -c $< -o $(BUILD)/user/terminalguest.o
	$(LD) -m elf_x86_64 -s -nostdlib -T user/user.ld -o $@ $(BUILD)/user/crt.o $(BUILD)/user/terminalguest.o $(BUILD)/root/usr/lib/libc.a
root-tree: $(BUILD)/root/usr/libexec/p9-terminaltest
.PHONY: smoke-terminal smoke-terminal-ahci
smoke-terminal: all rootfs
	P9_TERMINAL_TEST=1 P9_PLATFORM_TEST=1 P9_ROOT_IMAGE=$(BUILD)/rootfs.img $(PYTHON) tests/smoke.py $(BUILD)/project9.img
smoke-terminal-ahci: all rootfs
	P9_TERMINAL_TEST=1 P9_PLATFORM_TEST=1 P9_AHCI=1 P9_ROOT_IMAGE=$(BUILD)/rootfs.img $(PYTHON) tests/smoke.py $(BUILD)/project9.img

$(BUILD)/root/usr/include/p9signal.h: include/p9signal.h
	@mkdir -p $(@D)
	cp $< $@
root-tree: $(BUILD)/root/usr/include/p9signal.h

$(BUILD)/root/usr/libexec/p9-signaltest: tests/signalguest.c $(BUILD)/root/usr/lib/libc.a $(BUILD)/user/crt.o user/user.ld
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -fno-builtin -Ilib/libc/include -c $< -o $(BUILD)/user/signalguest.o
	$(LD) -m elf_x86_64 -s -nostdlib -T user/user.ld -o $@ $(BUILD)/user/crt.o $(BUILD)/user/signalguest.o $(BUILD)/root/usr/lib/libc.a
root-tree: $(BUILD)/root/usr/libexec/p9-signaltest
.PHONY: smoke-signal smoke-signal-ahci
smoke-signal: all rootfs
	P9_SIGNAL_TEST=1 P9_PLATFORM_TEST=1 P9_TERMINAL_TEST=1 P9_ROOT_IMAGE=$(BUILD)/rootfs.img $(PYTHON) tests/smoke.py $(BUILD)/project9.img
smoke-signal-ahci: all rootfs
	P9_SIGNAL_TEST=1 P9_PLATFORM_TEST=1 P9_TERMINAL_TEST=1 P9_AHCI=1 P9_ROOT_IMAGE=$(BUILD)/rootfs.img $(PYTHON) tests/smoke.py $(BUILD)/project9.img

$(BUILD)/lib/setjmp.o: lib/libc/setjmp.S
	@mkdir -p $(@D)
	$(CC) $(ASFLAGS) -c $< -o $@
$(BUILD)/root/usr/lib/crt0.o: lib/libc/crt0.S
	@mkdir -p $(@D)
	$(CC) $(ASFLAGS) -c $< -o $@
$(BUILD)/lib/math.o: lib/libm/math.c lib/libc/include/math.h
	@mkdir -p $(@D)
	$(CC) $(filter-out -mgeneral-regs-only,$(CFLAGS)) -fno-builtin -msse2 -Ilib/libc/include -c $< -o $@
$(BUILD)/root/usr/lib/libm.a: $(BUILD)/lib/math.o
	@mkdir -p $(@D)
	$(AR) rcs $@ $^
root-tree: $(BUILD)/root/usr/lib/libm.a $(BUILD)/root/usr/lib/crt0.o

$(BUILD)/root/usr/libexec/p9-compattest: tests/compatguest.c $(BUILD)/root/usr/lib/libc.a $(BUILD)/root/usr/lib/libm.a $(BUILD)/root/usr/lib/crt0.o user/user.ld
	@mkdir -p $(@D)
	$(CC) $(filter-out -mgeneral-regs-only,$(CFLAGS)) -fno-builtin -msse2 -Ilib/libc/include -c $< -o $(BUILD)/user/compatguest.o
	$(LD) -m elf_x86_64 -s -nostdlib -T user/user.ld -o $@ $(BUILD)/root/usr/lib/crt0.o $(BUILD)/user/compatguest.o $(BUILD)/root/usr/lib/libc.a $(BUILD)/root/usr/lib/libm.a
root-tree: $(BUILD)/root/usr/libexec/p9-compattest

# these pure functions can run on an amd64 host; guest tests cover other hosts
.PHONY: check-compat
check-compat: $(BUILD)/convert-test $(BUILD)/format-test
	$(BUILD)/convert-test
	$(BUILD)/format-test
	@if [ "$$(uname -m)" = x86_64 ]; then $(HOSTCC) -std=c11 -O2 -Wall -Wextra -Werror -fno-builtin -Ilib/libc/include tests/math.c lib/libm/math.c -o $(BUILD)/math-test && $(BUILD)/math-test; else echo 'libm: native amd64 host required; covered by guest test'; fi
$(BUILD)/convert-test: tests/convert.c lib/libc/convert.c lib/libc/ctype.c
	@mkdir -p $(@D)
	$(HOSTCC) -std=c11 -O2 -Wall -Wextra -Werror -fno-builtin -Derrno=p9_errno -Ilib/libc/include $^ -o $@
check: check-compat

.PHONY: check-pksh-native
check-pksh-native: root-tree
	$(PYTHON) tools/pksh-native-check.py $(CC) $(BUILD)
$(BUILD)/format-test: tests/format.c lib/libc/format.c lib/libc/string.c
	@mkdir -p $(@D)
	$(HOSTCC) -std=c11 -O2 -Wall -Wextra -Werror -fno-builtin -Derrno=p9_errno -Dsnprintf=p9_snprintf -Dvsnprintf=p9_vsnprintf -Dprintf=p9_printf -Dvprintf=p9_vprintf -Ilib/libc/include $^ -o $@

$(BUILD)/root/usr/libexec/p9-applicationtest: tests/applicationguest.c $(BUILD)/root/usr/lib/libc.a $(BUILD)/user/crt.o user/user.ld
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -fno-builtin -Ilib/libc/include -c $< -o $(BUILD)/user/applicationguest.o
	$(LD) -m elf_x86_64 -s -nostdlib -T user/user.ld -o $@ $(BUILD)/user/crt.o $(BUILD)/user/applicationguest.o $(BUILD)/root/usr/lib/libc.a
$(BUILD)/root/usr/libexec/p9-pkshtest: tests/pkshguest.c $(BUILD)/root/usr/lib/libc.a $(BUILD)/user/crt.o user/user.ld
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -fno-builtin -Ilib/libc/include -c $< -o $(BUILD)/user/pkshguest.o
	$(LD) -m elf_x86_64 -s -nostdlib -T user/user.ld -o $@ $(BUILD)/user/crt.o $(BUILD)/user/pkshguest.o $(BUILD)/root/usr/lib/libc.a
root-tree: $(BUILD)/root/usr/libexec/p9-applicationtest $(BUILD)/root/usr/libexec/p9-pkshtest
.PHONY: native-pksh rootfs-pksh smoke-pksh smoke-pksh-ahci run-pksh
native-pksh: check-pksh-native $(BUILD)/elf-test
	$(OBJCOPY) --strip-all $(BUILD)/pksh-native/ksh $(BUILD)/root/bin/ksh
	chmod 755 $(BUILD)/root/bin/ksh
	$(BUILD)/elf-test $(BUILD)/root/bin/ksh
	cp tests/pksh-test.ksh $(BUILD)/root/etc/pksh-test.ksh
rootfs-pksh: native-pksh
	makefs -t ffs -f 128 -o version=$(ROOTFS_VERSION),bsize=8192,fsize=1024 -s 32m $(BUILD)/rootfs-pksh.img $(BUILD)/root
smoke-pksh: all rootfs-pksh
	P9_PKSH_TEST=1 P9_SIGNAL_TEST=1 P9_TERMINAL_TEST=1 P9_PLATFORM_TEST=1 P9_ROOT_IMAGE=$(BUILD)/rootfs-pksh.img $(PYTHON) tests/smoke.py $(BUILD)/project9.img
smoke-pksh-ahci: all rootfs-pksh
	P9_AHCI=1 P9_PKSH_TEST=1 P9_SIGNAL_TEST=1 P9_TERMINAL_TEST=1 P9_PLATFORM_TEST=1 P9_ROOT_IMAGE=$(BUILD)/rootfs-pksh.img $(PYTHON) tests/smoke.py $(BUILD)/project9.img
run-pksh: all rootfs-pksh
	qemu-system-x86_64 -m 512 -smp 2 -drive file=$(BUILD)/project9.img,format=raw,if=ide,index=0,snapshot=on -drive file=$(BUILD)/rootfs-pksh.img,format=raw,if=ide,index=1,snapshot=on -serial stdio

$(BUILD)/calendar-test: tests/calendar.c lib/libc/calendar.c
	@mkdir -p $(@D)
	$(HOSTCC) -std=c11 -O2 -Wall -Wextra -Werror -fno-builtin -Derrno=p9_errno -Dgmtime=p9_gmtime -Dgmtime_r=p9_gmtime_r -Dlocaltime=p9_localtime -Dlocaltime_r=p9_localtime_r -Dstrftime=p9_strftime -Dsleep=p9_sleep -Ilib/libc/include $^ -o $@
.PHONY: check-calendar
check-calendar: $(BUILD)/calendar-test
	$(BUILD)/calendar-test
check: check-calendar

include usr/x11/build.mk

$(BUILD)/root/usr/libexec/p9-capacitytest: tests/capacityguest.c $(BUILD)/root/usr/lib/libc.a $(BUILD)/user/crt.o user/user.ld
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -fno-builtin -Ilib/libc/include -c $< -o $(BUILD)/user/capacityguest.o
	$(LD) -m elf_x86_64 -s -nostdlib -T user/user.ld -o $@ $(BUILD)/user/crt.o $(BUILD)/user/capacityguest.o $(BUILD)/root/usr/lib/libc.a
root-tree: $(BUILD)/root/usr/libexec/p9-capacitytest
.PHONY: smoke-capacity smoke-capacity-ahci
smoke-capacity: all rootfs
	P9_CAPACITY_TEST=1 P9_ROOT_IMAGE=$(BUILD)/rootfs.img $(PYTHON) tests/smoke.py $(BUILD)/project9.img
smoke-capacity-ahci: all rootfs
	P9_AHCI=1 P9_CAPACITY_TEST=1 P9_ROOT_IMAGE=$(BUILD)/rootfs.img $(PYTHON) tests/smoke.py $(BUILD)/project9.img

include usr/curses/amd64-build.mk
include usr/editors/nvi/amd64-build.mk

# the ram installer carries the release sets and uses bios reads
.PHONY: install-media run-installer smoke-installer smoke-installer-usb check-install-image
install-media: all stage-xbase $(BUILD)/ffs-host/fsck_ffs
	rm -rf $(BUILD)/root-install
	mkdir -p $(addprefix $(BUILD)/root-install/,bin sbin dev etc home root tmp usr/bin var mnt sets usr/share/doc)
	cp $(BUILD)/root/bin/* $(BUILD)/root-install/bin/
	cp $(BUILD)/root/sbin/* $(BUILD)/root-install/sbin/
	cp -a $(BUILD)/root/etc/. $(BUILD)/root-install/etc/
	$(PYTHON) tools/mkfastroot.py $(BUILD)/root-xbase $(BUILD)/kernel.elf $(BUILD)/kernel.bin $(BUILD)/boot.bin usr/x11/vendor/tinyx/fonts/sources $(BUILD)/root-install/sets $(BUILD)/ffs-host/fsck_ffs --mib $(INSTALL_ROOT_MIB)
	cp usr/sbin/ffs/vendor/zlib/LICENSE $(BUILD)/root-install/usr/share/doc/zlib-LICENSE.txt
	mkdir -p $(BUILD)/root-install/usr/share/man
	cp -a $(BUILD)/root/usr/share/man/. $(BUILD)/root-install/usr/share/man/
	chmod 1777 $(BUILD)/root-install/tmp
	mv $(BUILD)/root-install/bin/sh $(BUILD)/root-install/bin/p9sh
	ln -s ksh $(BUILD)/root-install/bin/sh
	printf 'base\n' > $(BUILD)/root-install/etc/p9-desktop
	printf 'hello\n' > $(BUILD)/root-install/hello
	if test -n "$(INSTALL_CONF)"; then cp "$(INSTALL_CONF)" $(BUILD)/root-install/install.conf; fi
	rm -f $(BUILD)/rootfs-install.img $(BUILD)/install.img $(BUILD)/installer-payload.img
	makefs -t ffs -f 64 -o version=$(INSTALL_FS_VERSION),bsize=8192,fsize=1024 -s 32m $(BUILD)/rootfs-install.img $(BUILD)/root-install
	$(PYTHON) tools/mkinstall.py $(BUILD)/project9.img $(BUILD)/rootfs-install.img $(BUILD)/install.img --payload $(BUILD)/installer-payload.img
run-installer: install-media
	test ! -e $(BUILD)/installer-target.img || { echo 'remove disposable installer-target.img first'; exit 1; }
	truncate -s 128M $(BUILD)/installer-target.img
	qemu-system-x86_64 -m 512 -smp 2 -drive file=$(BUILD)/install.img,format=raw,if=ide,index=0,snapshot=on -drive file=$(BUILD)/installer-target.img,format=raw,if=ide,index=1 -serial stdio
smoke-installer: install-media $(BUILD)/ffs-host/fsck_ffs
	$(PYTHON) tests/installer.py $(BUILD)/install.img $(BUILD)/installer-payload.img $(BUILD)/ffs-host/fsck_ffs
smoke-installer-usb: install-media $(BUILD)/ffs-host/fsck_ffs
	P9_INSTALL_USB=1 $(PYTHON) tests/installer.py $(BUILD)/install.img $(BUILD)/installer-payload.img $(BUILD)/ffs-host/fsck_ffs
check: check-install-image
$(BUILD)/kernel/storage.o $(BUILD)/kernel/user.o $(BUILD)/root/sbin/init: include/ramdisk.h
$(BUILD)/installcopy-test: tests/installcopy.c kernel/storage.c include/ramdisk.h
	@mkdir -p $(@D)
	$(HOSTCC) -std=c11 -O2 -Wall -Wextra -Werror -ffunction-sections -fdata-sections -Wl,--gc-sections -Iinclude $< -o $@
check-install-image: $(BUILD)/installcopy-test
	$(PYTHON) tests/installimage.py
	$(BUILD)/installcopy-test

include usr/bin/pager/build.mk
include usr/distrib/build.mk

.PHONY: rootfs-ufs2 smoke-ufs2 smoke-ufs2-ahci run-ufs2
rootfs-ufs2: root-tree $(BUILD)/storage-test
	rm -rf $(BUILD)/root-ufs2
	cp -a $(BUILD)/root $(BUILD)/root-ufs2
	$(PYTHON) -c 'from pathlib import Path; n=10*1024*1024; p=bytes(range(251)); Path("$(BUILD)/root-ufs2/large-test").write_bytes((p*((n+250)//251))[:n])'
	rm -f $(BUILD)/rootfs-ufs2.img
	makefs -t ffs -f 128 -o version=2,bsize=8192,fsize=1024 -s 64m $(BUILD)/rootfs-ufs2.img $(BUILD)/root-ufs2
	$(BUILD)/storage-test --ufs2-image $(BUILD)/rootfs-ufs2.img
smoke-ufs2 smoke-ufs2-ahci: all rootfs-ufs2
	P9_AHCI=$(if $(filter smoke-ufs2-ahci,$@),1,0) P9_ROOT_IMAGE=$(BUILD)/rootfs-ufs2.img $(PYTHON) tests/ufs2boot.py $(BUILD)/project9.img
run-ufs2: all rootfs-ufs2
	qemu-system-x86_64 -m 512 -smp 2 -drive file=$(BUILD)/project9.img,format=raw,if=ide,index=0,snapshot=on -drive file=$(BUILD)/rootfs-ufs2.img,format=raw,if=ide,index=1,snapshot=on -serial stdio

include usr/sbin/ffs/build.mk

.PHONY: rootfs-ffs1
rootfs-ffs1: root-tree
	makefs -t ffs -f 64 -o version=1,bsize=8192,fsize=1024 -s 32m $(BUILD)/rootfs-ffs1.img $(BUILD)/root

.PHONY: check-kmsg
check-kmsg:
	@mkdir -p $(BUILD)
	$(HOSTCC) -std=c11 -O2 -Wall -Wextra -Werror -Iinclude tests/kmsg.c -o $(BUILD)/kmsg-test
	$(BUILD)/kmsg-test
	$(HOSTCC) -std=c11 -O2 -Wall -Wextra -Werror -Iinclude tests/dmesg.c usr/bin/base/dmesg.c -o $(BUILD)/dmesg-test
	$(BUILD)/dmesg-test
check: check-kmsg

.PHONY: check-gm45
check-gm45: $(BUILD)/gm45-test
	$(BUILD)/gm45-test
$(BUILD)/gm45-test: tests/gm45.c drivers/graphics/gm45.c include/fb.h include/p9.h
	@mkdir -p $(@D)
	$(HOSTCC) -std=c11 -O2 -Wall -Wextra -Werror -DP9_GM45_TEST -Iinclude tests/gm45.c drivers/graphics/gm45.c -o $@
check: check-gm45

$(BUILD)/display-driver-test: tests/display_driver.c drivers/graphics/display.c include/fb.h include/p9.h
	@mkdir -p $(@D)
	$(HOSTCC) -std=c11 -O2 -Wall -Wextra -Werror -Iinclude $(filter %.c,$^) -o $@
.PHONY: check-display-driver
check-display-driver: $(BUILD)/display-driver-test
	$(BUILD)/display-driver-test
check: check-display-driver

.PHONY: check-base-rc
$(BUILD)/base-extra-host: usr/bin/base/extra.c
	$(HOSTCC) -D_POSIX_C_SOURCE=200809L -std=c11 -O2 -Wall -Wextra -Werror $< -o $@
check-base-rc: $(BUILD)/base-extra-host
	$(PYTHON) tests/base_rc.py $(BUILD)/base-extra-host
check: check-base-rc

.PHONY: check-font-cache
$(BUILD)/fontcache-test: tests/fontcache.c usr/x11/vendor/tinyx/dix/fontstubs.c
	@mkdir -p $(@D)
	$(HOSTCC) -O2 -ffunction-sections -fdata-sections -Iusr/x11/vendor/xorgproto/include -Iusr/x11/vendor/tinyx/include -Iusr/x11/vendor/tinyx/dix -Wl,--gc-sections $^ -o $@
check-font-cache: $(BUILD)/fontcache-test
	$(BUILD)/fontcache-test
check: check-font-cache
