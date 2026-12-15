# SPDX-License-Identifier: ISC
# OpenBSD libcurses port to the native Project9/amd64 ABI.
OBC := usr/curses/openbsd
OBC_OBJ := $(addprefix $(BUILD)/openbsd-curses/,$(patsubst %.c,%.o,$(shell cat $(OBC)/sources.list)))
OBC_FLAGS := -nostdinc -isystem $(shell $(CC) -print-file-name=include) -I$(OBC) -I$(OBC)/generated -Iusr/curses/compat -Ilib/libc/include -Iinclude -std=gnu11 -Os -ffreestanding -fno-builtin -fno-pie -fno-pic -fno-stack-protector -m64 -mno-red-zone -ffunction-sections -fdata-sections -DNDEBUG -DNCURSES_WIDECHAR=0 -D__project9__ -Werror=implicit-function-declaration
$(BUILD)/openbsd-curses/%.o: $(OBC)/%.c $(wildcard $(OBC)/*.h) $(wildcard usr/curses/compat/*.h) $(wildcard lib/libc/include/*.h lib/libc/include/sys/*.h) include/p9tty.h
	@mkdir -p $(@D)
	$(CC) $(OBC_FLAGS) -c $< -o $@
$(BUILD)/openbsd-curses/libcurses.a: $(OBC_OBJ)
	$(AR) rcs $@ $^
.PHONY: native-curses
native-curses: $(BUILD)/openbsd-curses/libcurses.a
$(BUILD)/openbsd-curses/cursesguest.o: tests/cursesguest.c $(OBC)/curses.h
	@mkdir -p $(@D)
	$(CC) $(OBC_FLAGS) -c $< -o $@
$(BUILD)/openbsd-curses/cursesguest: $(BUILD)/openbsd-curses/cursesguest.o $(BUILD)/openbsd-curses/libcurses.a $(BUILD)/root/usr/lib/crt0.o $(BUILD)/root/usr/lib/libc.a $(BUILD)/root/usr/lib/libm.a
	$(LD) -m elf_x86_64 -s -nostdlib --gc-sections -T user/user.ld -o $@ $(BUILD)/root/usr/lib/crt0.o $< --start-group $(filter %.a,$^) --end-group
native-curses: $(BUILD)/openbsd-curses/cursesguest

.PHONY: stage-curses smoke-curses smoke-curses-ahci
stage-curses: native-curses
	mkdir -p $(BUILD)/root/usr/include $(BUILD)/root/usr/lib $(BUILD)/root/usr/libexec $(BUILD)/root/usr/share/doc $(BUILD)/root/usr/share/terminfo
	cp $(BUILD)/openbsd-curses/libcurses.a $(BUILD)/root/usr/lib/
	cp $(addprefix $(OBC)/,curses.h term.h ncurses_dll.h unctrl.h termcap.h) $(BUILD)/root/usr/include/
	cp $(BUILD)/openbsd-curses/cursesguest $(BUILD)/root/usr/libexec/p9-cursestest
	cp rootfs/usr/share/doc/OpenBSD-curses-LICENSE.txt $(BUILD)/root/usr/share/doc/
	cp -a rootfs/usr/share/terminfo/. $(BUILD)/root/usr/share/terminfo/
root-tree: stage-curses
smoke-curses: all rootfs
	P9_CURSES_TEST=1 P9_ROOT_IMAGE=$(BUILD)/rootfs.img $(PYTHON) tests/smoke.py $(BUILD)/project9.img
smoke-curses-ahci: all rootfs
	P9_AHCI=1 P9_CURSES_TEST=1 P9_ROOT_IMAGE=$(BUILD)/rootfs.img $(PYTHON) tests/smoke.py $(BUILD)/project9.img
