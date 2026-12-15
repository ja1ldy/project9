# SPDX-License-Identifier: ISC
PAGER_BINS := $(addprefix $(BUILD)/root/bin/,man less)
PAGER_SRC := usr/bin/pager
$(BUILD)/user/pager.o: $(PAGER_SRC)/pager.c $(PAGER_SRC)/pager.h
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -Ilib/libc/include -c $< -o $@
$(PAGER_BINS): $(BUILD)/root/bin/%: $(PAGER_SRC)/%.c $(PAGER_SRC)/pager.h $(BUILD)/user/pager.o $(BUILD)/root/usr/lib/crt0.o $(BUILD)/root/usr/lib/libc.a $(BUILD)/elf-test user/user.ld
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -Ilib/libc/include -c $< -o $(BUILD)/user/pager-$*.o
	$(LD) -m elf_x86_64 -s -nostdlib -T user/user.ld -o $@ $(BUILD)/root/usr/lib/crt0.o $(BUILD)/user/pager-$*.o $(BUILD)/user/pager.o $(BUILD)/root/usr/lib/libc.a
	$(BUILD)/elf-test $@
.PHONY: native-pager stage-man check-pager
native-pager: $(PAGER_BINS)
stage-man: native-pager
	mkdir -p $(BUILD)/root/usr/share/man
	cp -a rootfs/usr/share/man/. $(BUILD)/root/usr/share/man/
root-tree: stage-man
check-pager:
	@mkdir -p $(BUILD)/pager-host
	$(HOSTCC) -D_POSIX_C_SOURCE=200809L -std=c11 -O2 -Wall -Wextra -Werror $(PAGER_SRC)/pager.c $(PAGER_SRC)/less.c -o $(BUILD)/pager-host/less
	$(PYTHON) tests/pager.py $(BUILD)/pager-host/less
check: check-pager
