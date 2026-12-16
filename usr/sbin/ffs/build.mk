# SPDX-License-Identifier: ISC
FFS_TOOL_SRC := usr/sbin/ffs/main.c usr/sbin/ffs/format.c usr/sbin/ffs/check.c drivers/block/block.c fs/ufs/ufs1.c fs/ufs/meta.c fs/ext2/ext2.c fs/vfs.c
FFS_TOOL_OBJ := $(patsubst %.c,$(BUILD)/ffs-tool/%.o,$(FFS_TOOL_SRC))
FFS_TOOL_BINS := $(addprefix $(BUILD)/root/sbin/,newfs fsck_ffs mount umount)
$(BUILD)/ffs-tool/%.o: %.c include/ffs_tools.h include/storage.h lib/libc/include/sys/ioctl.h lib/libc/include/sys/mount.h
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -Ilib/libc/include -fno-builtin -ffunction-sections -fdata-sections -c $< -o $@
$(BUILD)/ffs-tool/ffsutil: $(FFS_TOOL_OBJ) $(BUILD)/root/usr/lib/crt0.o $(BUILD)/root/usr/lib/libc.a $(BUILD)/elf-test user/user.ld
	$(LD) -m elf_x86_64 -s -nostdlib --gc-sections -T user/user.ld -o $@ $(BUILD)/root/usr/lib/crt0.o $(FFS_TOOL_OBJ) $(BUILD)/root/usr/lib/libc.a
	$(BUILD)/elf-test $@
$(FFS_TOOL_BINS): $(BUILD)/ffs-tool/ffsutil
	@mkdir -p $(@D)
	cp $< $@
$(BUILD)/ffs-host/newfs: $(FFS_TOOL_SRC) include/ffs_tools.h include/storage.h
	@mkdir -p $(@D)
	$(HOSTCC) -std=c11 -O2 -Wall -Wextra -Werror -DP9_FFS_HOST -Iinclude $(FFS_TOOL_SRC) -o $@
$(BUILD)/ffs-host/fsck_ffs: $(BUILD)/ffs-host/newfs
	ln -sf newfs $@
.PHONY: check-ffs-tools
check-ffs-tools: $(BUILD)/ffs-host/newfs $(BUILD)/ffs-host/fsck_ffs
check: check-ffs-tools
root-tree: $(FFS_TOOL_BINS)

FFS_ZLIB := usr/sbin/ffs/vendor/zlib
FFS_ZSRC := $(addprefix $(FFS_ZLIB)/,inflate.c inftrees.c inffast.c adler32.c crc32.c zutil.c)
FFS_ZOBJ := $(patsubst %.c,$(BUILD)/ffs-tool/%.o,$(FFS_ZSRC))
$(FFS_ZOBJ): $(BUILD)/ffs-tool/%.o: %.c $(wildcard $(FFS_ZLIB)/*.h)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -DZ_SOLO -Ilib/libc/include -fno-builtin -ffunction-sections -fdata-sections -c $< -o $@
$(BUILD)/ffs-tool/usr/sbin/ffs/extract.o: usr/sbin/ffs/extract.c usr/sbin/ffs/extract.h $(wildcard $(FFS_ZLIB)/*.h)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -DZ_SOLO -Ilib/libc/include -fno-builtin -ffunction-sections -fdata-sections -c $< -o $@
$(addprefix $(BUILD)/root/sbin/,setextract install): $(BUILD)/root/sbin/%: $(BUILD)/ffs-tool/usr/sbin/ffs/%.o $(BUILD)/ffs-tool/usr/sbin/ffs/extract.o $(FFS_ZOBJ) $(BUILD)/root/usr/lib/crt0.o $(BUILD)/root/usr/lib/libc.a $(BUILD)/elf-test user/user.ld
	@mkdir -p $(@D)
	$(LD) -m elf_x86_64 -s -nostdlib --gc-sections -T user/user.ld -o $@ $(filter-out $(BUILD)/root/usr/lib/crt0.o,$(filter %.o,$^)) $(BUILD)/root/usr/lib/crt0.o $(BUILD)/root/usr/lib/libc.a
	$(BUILD)/elf-test $@
root-tree: $(addprefix $(BUILD)/root/sbin/,setextract install)
$(BUILD)/ffs-host/setextract: usr/sbin/ffs/extract.c usr/sbin/ffs/setextract.c usr/sbin/ffs/extract.h $(FFS_ZSRC) $(wildcard $(FFS_ZLIB)/*.h)
	@mkdir -p $(@D)
	$(HOSTCC) -D_POSIX_C_SOURCE=200809L -DZ_SOLO -std=c11 -O2 -Wall -Wextra -Werror $(filter %.c,$^) -o $@
$(BUILD)/ffs-roundtrip: tests/ffs_roundtrip.c usr/sbin/ffs/format.c usr/sbin/ffs/check.c $(STORAGE_SRC) include/ffs_tools.h include/storage.h
	$(HOSTCC) -std=c11 -O2 -Wall -Wextra -Werror -Iinclude $(filter %.c,$^) -o $@
$(BUILD)/ffs-host/install-extract-test: tests/install_extract.c usr/sbin/ffs/extract.c usr/sbin/ffs/extract.h $(FFS_ZSRC) $(wildcard $(FFS_ZLIB)/*.h)
	@mkdir -p $(@D)
	$(HOSTCC) -D_POSIX_C_SOURCE=200809L -DZ_SOLO -std=c11 -O2 -Wall -Wextra -Werror $(filter %.c,$^) -o $@
check-ffs-tools: $(BUILD)/ffs-roundtrip $(BUILD)/ffs-host/setextract $(BUILD)/ffs-host/install-extract-test
	$(PYTHON) tests/ffs_tools.py $(BUILD)/ffs-host
	$(BUILD)/ffs-roundtrip
	$(PYTHON) tests/setextract.py $(BUILD)/ffs-host/setextract
	$(PYTHON) tests/setextract.py $(BUILD)/ffs-host/install-extract-test
.PHONY: stage-ffs-license
stage-ffs-license:
	mkdir -p $(BUILD)/root/usr/share/doc
	cp rootfs/usr/share/doc/zlib-LICENSE.txt $(BUILD)/root/usr/share/doc/
root-tree: stage-ffs-license

$(BUILD)/ffs-tool/usr/sbin/ffs/install.o: usr/sbin/ffs/install_target.h usr/sbin/ffs/install_hostname.h
$(BUILD)/install-target-test: tests/install_target.c usr/sbin/ffs/install_target.h
	@mkdir -p $(@D)
	$(HOSTCC) -std=c11 -O2 -Wall -Wextra -Werror $< -o $@
.PHONY: check-install-target
check-install-target: $(BUILD)/install-target-test
	$(BUILD)/install-target-test
check: check-install-target

$(BUILD)/ffs-tool/usr/sbin/ffs/install.o: usr/sbin/ffs/extract.h usr/sbin/ffs/install_target.h
.PHONY: check-fast-install
$(BUILD)/fast-image-test: tests/fast_image.c usr/sbin/ffs/extract.c usr/sbin/ffs/extract.h $(FFS_ZSRC) $(wildcard $(FFS_ZLIB)/*.h)
	@mkdir -p $(@D)
	$(HOSTCC) -D_POSIX_C_SOURCE=200809L -DZ_SOLO -std=c11 -O2 -Wall -Wextra -Werror $(filter %.c,$^) -o $@
$(BUILD)/block-bulk-test: tests/block_bulk.c drivers/block/block.c include/storage.h
	@mkdir -p $(@D)
	$(HOSTCC) -std=c11 -O2 -Wall -Wextra -Werror -Iinclude $(filter %.c,$^) -o $@
check-fast-install: $(BUILD)/fast-image-test $(BUILD)/block-bulk-test $(BUILD)/ffs-host/fsck_ffs
	$(PYTHON) tests/fast_image.py $(BUILD)/fast-image-test
	$(BUILD)/block-bulk-test
	$(PYTHON) tests/fast_root.py $(BUILD)/ffs-host/fsck_ffs
check: check-fast-install

$(BUILD)/install-hostname-test: tests/install_hostname.c usr/sbin/ffs/install_hostname.h
	@mkdir -p $(@D)
	$(HOSTCC) -std=c11 -O2 -Wall -Wextra -Werror $< -o $@
.PHONY: check-install-hostname
check-install-hostname: $(BUILD)/install-hostname-test
	$(BUILD)/install-hostname-test
check: check-install-hostname

.PHONY: check-ffs-large
check-ffs-large: $(BUILD)/ffs-host/newfs $(BUILD)/ffs-host/fsck_ffs $(BUILD)/storage-test
	$(PYTHON) tests/ffs_large.py $(BUILD)/ffs-host $(BUILD)/storage-test

$(BUILD)/root/sbin/install: $(BUILD)/ffs-tool/usr/sbin/ffs/format.o
$(BUILD)/ffs-tool/usr/sbin/ffs/install.o: usr/sbin/ffs/install_gpt.h
.PHONY: check-install-gpt
$(BUILD)/install-gpt-test: tests/install_gpt.c usr/sbin/ffs/install_gpt.h drivers/block/block.c drivers/block/partition.c include/storage.h
	$(HOSTCC) -std=c11 -O2 -Wall -Wextra -Werror -Iinclude $(filter %.c,$^) -o $@
check-install-gpt: $(BUILD)/install-gpt-test
	$(BUILD)/install-gpt-test
check: check-install-gpt
