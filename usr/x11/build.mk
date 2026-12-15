# SPDX-License-Identifier: ISC
include usr/x11/sources.mk
XDIR := usr/x11
XV := $(XDIR)/vendor/tinyx
XP := $(XDIR)/vendor/xorgproto/include
XD := include dix fb mi Xext render randr xfixes damageext dbe Xi miext/damage miext/shadow kdrive/src kdrive/memory os
XC := -O2 -std=gnu99 -ffreestanding -fno-pie -fno-pic -fno-stack-protector -fno-builtin -m64 -mno-red-zone -msse2 -fcommon -ffunction-sections -fdata-sections -Ilib/libc/include -I$(XDIR)/include -I$(XP) $(addprefix -I$(XV)/,$(XD)) -Iinclude -include $(XDIR)/include/compat.h
XDEFS := -D_XSERVER64 -DHAVE_CONFIG_H -DHAVE_DIX_CONFIG_H -DHAVE_KDRIVE_CONFIG_H -DTINYX_MEMORY_ONLY -DTINYX_NO_MITSHM -DVENDOR_STRING='"Project9"' -DVENDOR_RELEASE=1
XO := $(patsubst %.c,$(BUILD)/xbase/%.o,$(TINYX_SOURCES))
$(XO): $(BUILD)/xbase/%.o: $(XV)/%.c
	@mkdir -p $(@D)
	$(CC) $(XC) $(XDEFS) -c $< -o $@
.PHONY: xbase-objects
xbase-objects: $(XO)
$(BUILD)/xbase/host.o: usr/x11/xbase.c
	@mkdir -p $(@D)
	$(CC) $(XC) -c $< -o $@
$(BUILD)/xbase/xbase: $(XO) $(BUILD)/xbase/host.o $(BUILD)/root/usr/lib/crt0.o $(BUILD)/root/usr/lib/libc.a $(BUILD)/root/usr/lib/libm.a user/user.ld
	$(LD) -m elf_x86_64 -s -nostdlib --gc-sections -T user/user.ld -o $@ $(filter %.o,$^) --start-group $(filter %.a,$^) --end-group
.PHONY: native-xbase
native-xbase: $(BUILD)/xbase/xbase $(BUILD)/elf-test
	$(BUILD)/elf-test $(BUILD)/xbase/xbase

XF := usr/x11/fvwm
XL := $(XF)/vendor/libX11
FW := $(XF)/vendor/openbsd
XB := $(BUILD)/xlib
XLC := -O1 -std=gnu99 -ffreestanding -fno-pie -fno-pic -fno-stack-protector -fno-builtin -m64 -mno-red-zone -msse2 -fcommon -ffunction-sections -fdata-sections -Ilib/libc/include -I$(XF)/include -I$(XL)/include -I$(XL)/include/X11 -I$(XL)/src/xcms -I$(XL)/src/xlibi18n -I$(XP) -I$(XB)/include -Iinclude
XLO := $(patsubst $(XL)/src/%.c,$(XB)/%.o,$(wildcard $(XL)/src/*.c $(XL)/src/xlibi18n/*.c))
FWO := $(patsubst $(FW)/%.c,$(BUILD)/fvwm/%.o,$(wildcard $(FW)/fvwm/*.c $(FW)/libs/*.c))
$(XB)/makekeys: $(XL)/src/util/makekeys.c
	@mkdir -p $(@D)
	$(HOSTCC) -I$(XP) -o $@ $<
$(XB)/include/ks_tables.h: $(XB)/makekeys $(XP)/X11/keysymdef.h
	@mkdir -p $(@D)
	$< < $(word 2,$^) > $@
$(XB)/include/config.h: $(XF)/xlib-config.h
	@mkdir -p $(@D)
	cp $< $@
$(XB)/include/X11/Xpoll.h: usr/x11/include/X11/Xpoll.h
	@mkdir -p $(@D)
	cp $< $@
$(XLO): $(XB)/%.o: $(XL)/src/%.c $(XB)/include/config.h $(XB)/include/ks_tables.h $(XB)/include/X11/Xpoll.h
	@mkdir -p $(@D)
	$(CC) $(XLC) -DPROJECT9 -DHAVE_CONFIG_H -DX11_t -DTRANS_CLIENT -DNO_XLOCALEDIR -DMB_LEN_MAX=1 -c $< -o $@
.PHONY: xlib-objects
xlib-objects: $(XLO)
$(BUILD)/fvwm/config/config.h: $(XF)/fvwm-config.h
	@mkdir -p $(@D)
	cp $< $@
$(FWO): $(BUILD)/fvwm/%.o: $(FW)/%.c $(BUILD)/fvwm/config/config.h
	@mkdir -p $(@D)
	$(CC) $(XLC) -DPROJECT9 -I$(FW)/libs -include $(BUILD)/fvwm/config/config.h -iquote $(BUILD)/fvwm/config -c $< -o $@
.PHONY: fvwm-objects
fvwm-objects: $(FWO)
$(XB)/xtransport.o: $(XF)/xtransport.c $(XB)/include/config.h
	@mkdir -p $(@D)
	$(CC) $(XLC) -DHAVE_CONFIG_H -DX11_t -DTRANS_CLIENT -c $< -o $@
$(XB)/compat.o: $(XF)/compat.c
	@mkdir -p $(@D)
	$(CC) $(XLC) -c $< -o $@
$(XB)/libX11.a: $(XLO) $(XB)/xtransport.o $(XB)/compat.o
	$(AR) rcs $@ $^
$(BUILD)/fvwm/colors.o: $(XF)/colors.c
	@mkdir -p $(@D)
	$(CC) $(XLC) -c $< -o $@
$(BUILD)/fvwm/fvwm.bin: $(FWO) $(BUILD)/fvwm/colors.o $(XB)/libX11.a $(BUILD)/root/usr/lib/crt0.o $(BUILD)/root/usr/lib/libc.a $(BUILD)/root/usr/lib/libm.a user/user.ld
	$(LD) -m elf_x86_64 -s -nostdlib --gc-sections -T user/user.ld -o $@ $(filter %.o,$^) --start-group $(filter %.a,$^) --end-group
.PHONY: native-fvwm
native-fvwm: $(BUILD)/fvwm/fvwm.bin $(BUILD)/elf-test
	$(BUILD)/elf-test $(BUILD)/fvwm/fvwm.bin
$(BUILD)/xbase/xinit.o: usr/x11/apps/vendor/xinit/xinit.c
	@mkdir -p $(@D)
	$(CC) $(XLC) -D_POSIX_SOURCE -DRETSIGTYPE=void -DBINDIR='"/usr/X11/bin"' -DSHELL='"/bin/ksh"' -c $< -o $@
$(BUILD)/xbase/xinit: $(BUILD)/xbase/xinit.o $(XB)/libX11.a $(BUILD)/root/usr/lib/crt0.o $(BUILD)/root/usr/lib/libc.a $(BUILD)/root/usr/lib/libm.a user/user.ld
	$(LD) -m elf_x86_64 -s -nostdlib --gc-sections -T user/user.ld -o $@ $(filter %.o,$^) --start-group $(filter %.a,$^) --end-group
.PHONY: native-xinit
native-xinit: $(BUILD)/xbase/xinit $(BUILD)/elf-test
	$(BUILD)/elf-test $(BUILD)/xbase/xinit
$(BUILD)/xbase/check.o: usr/x11/check.c
	@mkdir -p $(@D)
	$(CC) $(XLC) -c $< -o $@
$(BUILD)/xbase/xbase-client: $(BUILD)/xbase/check.o $(XB)/libX11.a $(BUILD)/root/usr/lib/crt0.o $(BUILD)/root/usr/lib/libc.a $(BUILD)/root/usr/lib/libm.a user/user.ld
	$(LD) -m elf_x86_64 -s -nostdlib --gc-sections -T user/user.ld -o $@ $(filter %.o,$^) --start-group $(filter %.a,$^) --end-group
$(BUILD)/xbase/startx: usr/x11/apps/vendor/xinit/startx.cpp tools/xsession.py
	$(PYTHON) tools/xsession.py $(CC) $< $@
$(BUILD)/xbase/xinitrc: usr/x11/apps/vendor/xinit/xinitrc.cpp tools/xsession.py
	$(PYTHON) tools/xsession.py $(CC) $< $@
include usr/x11/widgets.mk
.PHONY: native-x11 stage-xbase xbase-package rootfs-xbase smoke-xbase smoke-xbase-ahci run-xbase smoke-fvwm
native-x11: native-xbase native-fvwm native-xinit native-desktop $(BUILD)/xbase/xbase-client $(BUILD)/xbase/startx $(BUILD)/xbase/xinitrc native-pksh
	$(BUILD)/elf-test $(BUILD)/xbase/xbase-client
	@sh -n $(BUILD)/xbase/startx && sh -n $(BUILD)/xbase/xinitrc
stage-xbase: native-x11
	rm -rf $(BUILD)/root-xbase
	cp -a $(BUILD)/root $(BUILD)/root-xbase
	mkdir -p $(BUILD)/root-xbase/usr/X11/bin $(BUILD)/root-xbase/usr/X11/lib $(BUILD)/root-xbase/etc/X11/xinit $(BUILD)/root-xbase/tmp/.X11-unix
	chmod 1777 $(BUILD)/root-xbase/tmp/.X11-unix
	cp $(BUILD)/xbase/xbase $(BUILD)/xbase/xinit $(BUILD)/xbase/xbase-client $(BUILD)/xbase/startx $(BUILD)/root-xbase/usr/X11/bin/
	cp $(BUILD)/fvwm/fvwm.bin $(BUILD)/root-xbase/usr/X11/bin/fvwm
	cp $(DESKTOP_BINS) $(BUILD)/root-xbase/usr/X11/bin/
	cp $(WLIBS) $(BUILD)/root-xbase/usr/X11/lib/
	$(AR) rcs $(BUILD)/root-xbase/usr/X11/lib/libXcompat.a $(WB)/native.o
	cp $(BUILD)/xbase/startx $(BUILD)/root-xbase/bin/startx
	cp $(BUILD)/xbase/xinitrc $(BUILD)/root-xbase/etc/X11/xinit/xinitrc
	cp $(BUILD)/xbase/xinitrc $(BUILD)/root-xbase/etc/X11/Xsession
	cp $(BUILD)/xbase/xinitrc $(BUILD)/root-xbase/usr/X11/bin/xsession
	cp usr/x11/session/fvwmrc $(BUILD)/root-xbase/etc/system.fvwmrc
	cp $(XB)/libX11.a $(BUILD)/root-xbase/usr/X11/lib/
	mkdir -p $(BUILD)/root-xbase/usr/X11/share/licenses
	cp $(XV)/COPYING $(BUILD)/root-xbase/usr/X11/share/licenses/TinyX-GPL-3.0.txt
	cp $(XL)/COPYING $(BUILD)/root-xbase/usr/X11/share/licenses/Xlib.txt
	cp $(FW)/COPYING $(BUILD)/root-xbase/usr/X11/share/licenses/FVWM.txt
	cp usr/x11/apps/vendor/xinit/COPYING $(BUILD)/root-xbase/usr/X11/share/licenses/xinit.txt
	mkdir -p $(BUILD)/root-xbase/usr/X11/share/licenses/xorgproto
	cp $(XDIR)/vendor/xorgproto/COPYING-* $(BUILD)/root-xbase/usr/X11/share/licenses/xorgproto/
	for d in $(XV)/fonts/sources/*; do if test -f "$$d/COPYING"; then cp "$$d/COPYING" "$(BUILD)/root-xbase/usr/X11/share/licenses/$${d##*/}.txt"; fi; done
	mkdir -p $(BUILD)/root-xbase/usr/X11/include/X11
	cp -a $(XP)/X11/. $(BUILD)/root-xbase/usr/X11/include/X11/
	cp -a $(XL)/include/X11/. $(BUILD)/root-xbase/usr/X11/include/X11/
	for l in $(WH); do cp -a $(WV)/$$l/include/X11/. $(BUILD)/root-xbase/usr/X11/include/X11/; done
	for l in $(WH) xterm; do cp $(WV)/$$l/COPYING $(BUILD)/root-xbase/usr/X11/share/licenses/$$l.txt; done
	for a in $(APPS); do cp $(AV)/$$a/COPYING $(BUILD)/root-xbase/usr/X11/share/licenses/$$a.txt; done
	cp $(AV)/xbitmaps.LICENSE $(BUILD)/root-xbase/usr/X11/share/licenses/xbitmaps.txt
	cp $(AV)/libXau.LICENSE $(BUILD)/root-xbase/usr/X11/share/licenses/libXau.txt
xbase-package: stage-xbase
	tar -czf $(BUILD)/xbase.tgz -C $(BUILD)/root-xbase usr/X11 etc/X11 etc/system.fvwmrc bin/startx
rootfs-xbase: stage-xbase $(BUILD)/widgets/p9-xtermtest $(BUILD)/widgets/p9-xttimertest
	cp $(BUILD)/widgets/p9-xtermtest $(BUILD)/widgets/p9-xttimertest $(BUILD)/root-xbase/usr/libexec/
	cp tests/fvwm-exec-test.rc tests/fvwm-exec-test.ksh $(BUILD)/root-xbase/etc/X11/xinit/
	makefs -t ffs -f 128 -o version=$(ROOTFS_VERSION),bsize=8192,fsize=1024 -s 64m $(BUILD)/rootfs-xbase.img $(BUILD)/root-xbase
smoke-xbase: all rootfs-xbase
	P9_XBASE_TEST=1 P9_PKSH_TEST=1 P9_ROOT_IMAGE=$(BUILD)/rootfs-xbase.img $(PYTHON) tests/smoke.py $(BUILD)/project9.img
smoke-xbase-ahci: all rootfs-xbase
	P9_AHCI=1 P9_XBASE_TEST=1 P9_PKSH_TEST=1 P9_ROOT_IMAGE=$(BUILD)/rootfs-xbase.img $(PYTHON) tests/smoke.py $(BUILD)/project9.img
smoke-fvwm: all rootfs-xbase
	P9_FVWM_TEST=1 P9_ROOT_IMAGE=$(BUILD)/rootfs-xbase.img $(PYTHON) tests/smoke.py $(BUILD)/project9.img
# The interactive desktop boots into native ksh; smoke tests retain the bootstrap shell.
.PHONY: rootfs-desktop
rootfs-desktop: stage-xbase
	mv $(BUILD)/root-xbase/bin/sh $(BUILD)/root-xbase/bin/p9sh
	ln -s ksh $(BUILD)/root-xbase/bin/sh
	printf "desktop\n" > $(BUILD)/root-xbase/etc/p9-desktop
	makefs -t ffs -f 128 -o version=$(ROOTFS_VERSION),bsize=8192,fsize=1024 -s 64m $(BUILD)/rootfs-desktop.img $(BUILD)/root-xbase
run-xbase: all rootfs-desktop
	qemu-system-x86_64 -m 512 -smp 2 -drive file=$(BUILD)/project9.img,format=raw,if=ide,index=0,snapshot=on -drive file=$(BUILD)/rootfs-desktop.img,format=raw,if=ide,index=1,snapshot=on -serial stdio

.PHONY: smoke-xterm smoke-xterm-ahci
smoke-xterm: all rootfs-xbase
	P9_XTERM_TEST=1 P9_XBASE_TEST=1 P9_ROOT_IMAGE=$(BUILD)/rootfs-xbase.img $(PYTHON) tests/smoke.py $(BUILD)/project9.img
smoke-xterm-ahci: all rootfs-xbase
	P9_AHCI=1 P9_XTERM_TEST=1 P9_XBASE_TEST=1 P9_ROOT_IMAGE=$(BUILD)/rootfs-xbase.img $(PYTHON) tests/smoke.py $(BUILD)/project9.img
$(BUILD)/widgets/p9-xtermtest: tests/xtermguest.c $(BUILD)/root/usr/lib/crt0.o $(BUILD)/root/usr/lib/libc.a user/user.ld $(BUILD)/elf-test
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -Ilib/libc/include -c $< -o $(BUILD)/widgets/xtermguest.o
	$(LD) -m elf_x86_64 -s -nostdlib -T user/user.ld -o $@ $(BUILD)/root/usr/lib/crt0.o $(BUILD)/widgets/xtermguest.o $(BUILD)/root/usr/lib/libc.a
	$(BUILD)/elf-test $@

.PHONY: smoke-xstress smoke-xstress-ahci
smoke-xstress: all rootfs-xbase
	P9_REQUIRE_FB=1 P9_XSTRESS_TEST=1 P9_PLATFORM_TEST=1 P9_ROOT_IMAGE=$(BUILD)/rootfs-xbase.img $(PYTHON) tests/smoke.py $(BUILD)/project9.img
smoke-xstress-ahci: all rootfs-xbase
	P9_AHCI=1 P9_REQUIRE_FB=1 P9_XSTRESS_TEST=1 P9_PLATFORM_TEST=1 P9_ROOT_IMAGE=$(BUILD)/rootfs-xbase.img $(PYTHON) tests/smoke.py $(BUILD)/project9.img

$(WB)/xttimer.o: tests/xttimer.c $(XB)/include/config.h $(XB)/include/X11/Xpoll.h
	@mkdir -p $(@D)
	$(CC) $(WC) -c $< -o $@
$(WB)/p9-xttimertest: $(WB)/xttimer.o $(WDEPS) $(WB)/native.o $(BUILD)/elf-test
	$(LD) -m elf_x86_64 -s -nostdlib --gc-sections -T user/user.ld -o $@ $(filter %.o,$^) --start-group $(filter %.a,$^) --end-group
	$(BUILD)/elf-test $@
.PHONY: smoke-xttimer
smoke-xttimer: all rootfs-xbase
	P9_XT_TIMER_TEST=1 P9_ROOT_IMAGE=$(BUILD)/rootfs-xbase.img $(PYTHON) tests/smoke.py $(BUILD)/project9.img
