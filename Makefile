# Project9 contributions are under ISC. See LICENSE for scope and upstream terms.
MAKEFLAGS += --no-builtin-rules
PYTHON ?= python3
ARCH ?= i386
ifneq ($(ARCH),i386)
$(error Project9 supports only ARCH=i386)
endif
FILESYSTEM ?= ext2
PROFILE := build/$(ARCH)$(if $(filter xv6-fs,$(FILESYSTEM)),/legacy)
BUILD := $(PROFILE)
BOOT_IMAGE := $(PROFILE)/$(if $(filter xv6-fs,$(FILESYSTEM)),xv6-legacy.img,xv6.img)
DEFAULT_FS := $(PROFILE)/$(if $(filter xv6-fs,$(FILESYSTEM)),fs.xv6.img,install.img)
.DEFAULT_GOAL := .build

# probe complete toolchains including cross compilers
# honor an explicitly supplied toolchain prefix
ifeq ($(origin TOOLPREFIX),undefined)
TOOLPREFIX := $(shell for p in i386-jos-elf- i386-elf- i686-elf- i686-linux-gnu- i386-linux-gnu- ''; do \
    for t in gcc ld objdump objcopy ar; do command -v "$${p}$$t" >/dev/null 2>&1 || continue 2; done; \
    printf '' | "$${p}gcc" -m32 -march=i486 -mgeneral-regs-only -x c -c -o /dev/null - >/dev/null 2>&1 || continue; \
    "$${p}ld" -V 2>/dev/null | grep -q 'elf_i386' || continue; \
    printf '%s' "$$p"; exit 0; done; printf '%s' NOT_FOUND)
ifeq ($(TOOLPREFIX),NOT_FOUND)
$(error No i386 GCC/binutils toolchain found. Install gcc-i686-linux-gnu and binutils-i686-linux-gnu on Debian, or set TOOLPREFIX explicitly)
endif
endif

CCACHE ?= $(shell command -v ccache 2>/dev/null)
CC = $(if $(strip $(CCACHE)),$(CCACHE) ,)$(TOOLPREFIX)gcc
AS = $(TOOLPREFIX)gas
LD = $(TOOLPREFIX)ld
OBJCOPY = $(TOOLPREFIX)objcopy
OBJDUMP = $(TOOLPREFIX)objdump
AR = $(TOOLPREFIX)ar
CFLAGS = -Iinclude -fno-pic -static -fno-builtin -fno-strict-aliasing -fno-asynchronous-unwind-tables -fcf-protection=none -O2 -Wall -MD -ggdb -m32 -march=i486 -mgeneral-regs-only -Wno-array-bounds -Wno-infinite-recursion -fno-omit-frame-pointer
CFLAGS += $(shell $(CC) -fno-stack-protector -E -x c /dev/null >/dev/null 2>&1 && echo -fno-stack-protector)
ASFLAGS = -Iinclude -m32 -march=i486 -mgeneral-regs-only -gdwarf-2 -Wa,-divide
# freebsd ld wants elf i386 fbsd
LDFLAGS += -m $(shell $(LD) -V | grep elf_i386 2>/dev/null | head -n 1)

# disable pie when possible for ubuntu 16 10 toolchain
ifneq ($(shell $(CC) -dumpspecs 2>/dev/null | grep -e '[^f]no-pie'),)
CFLAGS += -fno-pie -no-pie
endif
ifneq ($(shell $(CC) -dumpspecs 2>/dev/null | grep -e '[^f]nopie'),)
CFLAGS += -fno-pie -nopie
endif

KSRCS := $(wildcard arch/x86/kernel/*.c arch/x86/kernel/*.S drivers/tty/*.c drivers/graphics/framebuffer/*.c drivers/graphics/intel/*.c drivers/entropy/*.c drivers/rtc/*.c drivers/input/*.c drivers/block/*.c drivers/pci/*.c drivers/net/*.c drivers/usb/*.c fs/*.c fs/ext2/*.c kernel/*.c mm/*.c)
ifeq ($(FILESYSTEM),xv6-fs)
CFLAGS += -DP9_LEGACY_ROOT
KSRCS := $(filter-out fs/fs.c fs/operations.c,$(KSRCS)) $(wildcard fs/legacy/*.c)
endif
KOBJS := $(patsubst %,$(BUILD)/%.o,$(basename $(KSRCS))) $(BUILD)/vectors.o
PAGER := $(BUILD)/usr/lib/pager.o
ULIB := $(filter-out $(PAGER),$(patsubst %,$(BUILD)/%.o,$(basename $(wildcard usr/lib/*.c usr/lib/*.S))))
USRC := $(wildcard usr/bin/*.c usr/tests/*.c usr/init/*.c)
USER_PROGRAMS := $(basename $(notdir $(USRC)))
ifeq ($(FILESYSTEM),xv6-fs)
USER_PROGRAMS := $(filter-out nsfbtest,$(USER_PROGRAMS))
endif
UPROGS := $(addprefix $(BUILD)/bin/,$(USER_PROGRAMS)) $(BUILD)/bin/[ $(BUILD)/bin/pkgplan $(BUILD)/bin/pkg_add $(BUILD)/bin/pkg_info
ROOTFS := $(BUILD)/rootfs
ifeq ($(FILESYSTEM),ext2)
UPROGS += $(BUILD)/bin/install $(BUILD)/bin/netsurf
X11_SERVER := $(BUILD)/x11/tinyx
VI32 := $(BUILD)/vi/vi
TOP32 := $(BUILD)/top/top
VI_PROGRAM = $(VI32)
NVI_PROGRAM = $(BUILD)/nvi/nvi
TOP_PROGRAM = $(TOP32)
X11_APPS := $(addprefix $(BUILD)/x11/,xdpyinfo xprop xwininfo xkill xrandr p9font)
X11_UPSTREAM := $(addprefix $(BUILD)/x11-upstream/bin/,xsetroot xset xmodmap xhost xrdb xeyes xclock xinit xlogo xmessage xev xcalc xmem)
X11_STARTX := $(BUILD)/x11-upstream/bin/startx
X11_XINITRC := usr/x11/apps/.xinitrc
X11_XSERVERRC := usr/x11/apps/.xserverrc
FVWM_PROGRAM := $(BUILD)/x11/fvwm
WM_RELEASE_PROGRAMS := $(addprefix $(BUILD)/windowmaker/,wmaker WPrefs wmaker.inst wmsetbg wdread wdwrite geticonset seticons wxcopy wxpaste wmagnify getstyle setstyle)
WM_RELEASE_DATA := $(shell find usr/x11/windowmaker/vendor/WindowMaker-0.96.0/WindowMaker usr/x11/windowmaker/vendor/WindowMaker-0.96.0/WINGs/Resources usr/x11/windowmaker/vendor/WindowMaker-0.96.0/WPrefs.app/xpm usr/x11/windowmaker/vendor/WindowMaker-0.96.0/doc -type f) $(wildcard usr/x11/windowmaker/*.conf usr/x11/windowmaker/plmenu usr/x11/windowmaker/*.1) usr/x11/windowmaker/stage.py $(wildcard usr/x11/windowmaker/vendor/WindowMaker-0.96.0/COPYING* usr/x11/windowmaker/vendor/WindowMaker-0.96.0/AUTHORS usr/x11/windowmaker/vendor/WindowMaker-0.96.0/WPrefs.app/WPrefs.xpm usr/x11/windowmaker/fontdeps/vendor/*/COPYING)
XTERM_PROGRAM := $(BUILD)/x11/xterm
X11_LOCALE := usr/x11/fvwm/locale
X11_LOCALE_FILES := $(X11_LOCALE)/locale.dir $(X11_LOCALE)/C/XLC_LOCALE
endif
ROOTFS_INPUTS := $(shell find rootfs -print | sed 's/ /\\ /g')
ROOTFS_TEXT := $(wildcard rootfs/etc/motd rootfs/etc/hostname rootfs/etc/fvwmrc rootfs/usr/share/man/*.[125])
MANPAGES := $(addprefix $(BUILD)/,$(filter rootfs/usr/share/man/%,$(ROOTFS_TEXT)))
ROOTFS_BINS := $(addprefix $(ROOTFS)/bin/,$(notdir $(UPROGS)))
LINK = $(LD) $(LDFLAGS) -z max-page-size=4096 --build-id=none
# show the operation and target v 1 prints the commands for debugging
ifeq ($(V),1)
Q :=
quiet =
else
Q := @
quiet = @printf '  %-8s %s\n' '$(1)' '$(2)'
# these small binaries deliberately use n keep the warning in verbose builds
SMALL_LINK_WARNINGS := $(shell $(LD) --help 2>/dev/null | \
	grep -q -- '--no-warn-rwx-segments' && printf '%s' --no-warn-rwx-segments)
endif
SMALL_LINK = $(LINK) -N $(SMALL_LINK_WARNINGS)
vpath %.c usr/bin usr/tests usr/init

$(BUILD)/%.o: %.c
	$(Q)mkdir -p $(@D)
	$(call quiet,CC,$@)
	$(Q)$(CC) $(CFLAGS) -c -o $@ $<

$(BUILD)/%.o: %.S
	$(Q)mkdir -p $(@D)
	$(call quiet,AS,$@)
	$(Q)$(CC) $(CFLAGS) -c -o $@ $<

BOOT := $(BUILD)/boot/pc
BTX := $(BOOT)/btx
BOOT_STAGE_ADDR := 0x20000
BOOT_CLIENT := $(BTX)/btxcsu.o $(BTX)/btxsys.o $(BTX)/btxv86.o \
	$(BOOT)/main.o $(BOOT)/console.o $(BOOT)/options.o $(BOOT)/kernel.o $(BOOT)/handoff.o $(BOOT)/video.o $(BOOT)/hardware.o $(BOOT)/artwork.o

$(BTX)/%.o: CFLAGS += -Iboot/pc
$(BTX)/btx.o: CFLAGS += -DBTX_FLAGS=0
$(BOOT)/mbr.o: CFLAGS += -DBOOT_STAGE_ADDR=$(BOOT_STAGE_ADDR)
$(BOOT)/mbr.o: Makefile
$(BOOT)/main.o $(BOOT)/console.o $(BOOT)/options.o $(BOOT)/kernel.o $(BOOT)/video.o $(BOOT)/hardware.o: CFLAGS += -Os

$(BOOT)/mbr.elf: $(BOOT)/mbr.o boot/pc/flat.ld Makefile
	$(call quiet,LD,$@)
	$(Q)$(LINK) --defsym=boot_origin=0x7c00 --defsym=boot_size=512 -T boot/pc/flat.ld -o $@ $<

$(BTX)/btx.elf: $(BTX)/btx.o boot/pc/flat.ld Makefile
	$(call quiet,LD,$@)
	$(Q)$(LINK) --defsym=boot_origin=0x9000 --defsym=boot_size=0 -T boot/pc/flat.ld -o $@ $<

$(BOOT)/mbr $(BTX)/btx: %: %.elf
	$(call quiet,OBJCOPY,$@)
	$(Q)$(OBJCOPY) -O binary -j .text $< $@

$(BTX)/btxldr.elf: $(BTX)/btxldr.o boot/pc/btxldr.ld Makefile
	$(call quiet,LD,$@)
	$(Q)$(LINK) --defsym=boot_stage_addr=$(BOOT_STAGE_ADDR) -T boot/pc/btxldr.ld -o $@ $<

$(BTX)/btxldr: $(BTX)/btxldr.elf
	$(call quiet,OBJCOPY,$@)
	$(Q)$(OBJCOPY) -O binary -j .text -j .data $< $@

$(BOOT)/artwork.o: boot/pc/menu.vga
	$(Q)mkdir -p $(@D)
	$(call quiet,OBJCOPY,$@)
	$(Q)cd boot/pc && $(OBJCOPY) -I binary -O elf32-i386 -B i386 \
		--rename-section .data=.rodata,alloc,load,readonly,data,contents menu.vga ../../$@

$(BOOT)/client.elf: $(BOOT_CLIENT) boot/pc/client.ld
	$(call quiet,LD,$@)
	$(Q)$(SMALL_LINK) -s -T boot/pc/client.ld -o $@ $(BOOT_CLIENT)

$(BOOT)/stage: $(BTX)/btxldr $(BTX)/btx $(BOOT)/client.elf
	$(call quiet,PACK,$@)
	$(Q)test "$$(wc -c < $(BTX)/btxldr)" -le 4096 || { echo 'BTX loader exceeds one page' >&2; exit 1; }
	$(Q)dd if=$(BTX)/btxldr of=$@.tmp bs=4096 count=1 conv=sync status=none
	$(Q)cat $(BTX)/btx $(BOOT)/client.elf >> $@.tmp
	$(Q)mv $@.tmp $@

$(BUILD)/mkboot: tools/mkboot.c boot/pc/layout.h
	$(Q)mkdir -p $(@D)
	$(call quiet,HOSTCC,$@)
	$(Q)$(HOSTCC) -Wall -Wextra -o $@ $<

$(BUILD)/entryother: $(BUILD)/arch/x86/kernel/entryother.o
	$(call quiet,LD,$@.elf)
	$(Q)$(SMALL_LINK) -e start -Ttext 0x7000 -o $@.elf $<
	$(call quiet,OBJCOPY,$@)
	$(Q)$(OBJCOPY) -S -O binary -j .text $@.elf $@

$(BUILD)/initcode: $(BUILD)/usr/init/initcode.o
	$(call quiet,LD,$@.elf)
	$(Q)$(SMALL_LINK) -e start -Ttext 0 -o $@.elf $<
	$(call quiet,OBJCOPY,$@)
	$(Q)$(OBJCOPY) -S -O binary -j .text $@.elf $@

$(BUILD)/%_bin.o: $(BUILD)/%
	$(call quiet,OBJCOPY,$@)
	$(Q)cd $(BUILD) && $(OBJCOPY) -I binary -O elf32-i386 -B i386 $* $*_bin.o

$(BUILD)/vectors.S: tools/vectors.pl
	$(Q)mkdir -p $(@D)
	$(call quiet,GEN,$@)
	$(Q)perl $< > $@

$(BUILD)/vectors.o: $(BUILD)/vectors.S
	$(call quiet,AS,$@)
	$(Q)$(CC) $(CFLAGS) -c -o $@ $<

KERNEL_SSP := $(addprefix $(BUILD)/,fs/exec.o fs/sysfile.o kernel/syscall.o kernel/sysproc.o kernel/posix.o kernel/pledge.o kernel/unveil.o mm/usercopy.o)
$(KERNEL_SSP): private CFLAGS += -fstack-protector-strong -mstack-protector-guard=tls -mstack-protector-guard-reg=gs -mstack-protector-guard-offset=0

KERNEL_OBJS := $(filter-out $(BUILD)/arch/x86/kernel/entryother.o,$(KOBJS)) $(BUILD)/initcode_bin.o $(BUILD)/entryother_bin.o
$(BUILD)/kernel.elf: $(KERNEL_OBJS) arch/x86/kernel/kernel.ld
	$(call quiet,LD,$@)
	$(Q)$(LINK) -T arch/x86/kernel/kernel.ld -o $@ $(KERNEL_OBJS)

$(BOOT_IMAGE): $(BUILD)/kernel.elf $(BOOT)/mbr $(BOOT)/stage $(BUILD)/mkboot
	$(call quiet,IMAGE,$@)
	$(Q)$(BUILD)/mkboot $@.tmp $(BOOT)/mbr $(BOOT)/stage $<
	$(Q)mv $@.tmp $@

$(BUILD)/user/%.o: private CFLAGS += -fstack-protector-strong -mstack-protector-guard=global
$(BUILD)/user/%.o: %.c
	$(Q)mkdir -p $(@D)
	$(call quiet,CC,$@)
	$(Q)$(CC) $(CFLAGS) -c -o $@ $<

$(BUILD)/bin/man $(BUILD)/bin/less: $(PAGER)

$(BUILD)/bin/%: $(BUILD)/user/%.o $(ULIB) usr/lib/user.ld
	$(Q)mkdir -p $(@D)
	$(call quiet,LD,$@)
	$(Q)$(SMALL_LINK) -s -T usr/lib/user.ld -o $@ $(filter %.o,$^)

HOSTCC ?= cc
MKE2FS ?= mke2fs
E2FSCK ?= e2fsck
DEBUGFS ?= debugfs

ROOT_MIB ?= 128
ROOT_BLOCK ?= 1024
ROOT_IMAGE = $(PYTHON) tools/osimage.py --size $(ROOT_MIB) --block $(ROOT_BLOCK) \
             --mke2fs "$(MKE2FS)" --e2fsck "$(E2FSCK)" --debugfs "$(DEBUGFS)" --filesystem $(FILESYSTEM)

ifeq ($(FILESYSTEM),ext2)
ROOT_IMAGE += --journal
endif

ifeq ($(FILESYSTEM),xv6-fs)
LEGACY_CHECK := $(BUILD)/legacy-fsck
ROOT_IMAGE += --legacy-check "$(LEGACY_CHECK)"
endif

$(BUILD)/legacy-fsck: tools/fsck.c include/legacyfs.h include/fscheck.h include/fs.h include/p9records.h include/types.h include/mode.h include/param.h
	$(Q)mkdir -p $(@D)
	$(call quiet,HOSTCC,$@)
	$(Q)$(HOSTCC) -idirafter include -Wall -Wextra -o $@ $<

# build a fresh tree so removed files cannot linger in the image
ifdef X11_SERVER
X11_LICENSES := usr/x11/vendor/tinyx/COPYING usr/x11/vendor/tinyx/LICENSE.md \
  $(wildcard usr/x11/vendor/tinyx/fonts/sources/*/COPYING usr/x11/vendor/xorgproto/COPYING-*) \
  usr/x11/vendor/freetype/docs/FTL.TXT usr/x11/fonts/NOTICE \
  usr/x11/fvwm/vendor/openbsd/COPYING usr/x11/fvwm/vendor/libX11/COPYING \
  $(wildcard usr/x11/xterm/vendor/*/COPYING usr/x11/apps/vendor/*/COPYING usr/x11/apps/vendor/*.LICENSE)
$(BUILD)/x11/NOTICES: $(X11_LICENSES)
	$(Q)mkdir -p $(@D)
	$(call quiet,TEXT,$@)
	$(Q)for license in $^; do printf '\n%s\n\n' "$$license"; cat "$$license"; done > $@.tmp
	$(Q)mv $@.tmp $@
endif

$(ROOTFS): $(ROOTFS_INPUTS) rootfs/etc/pkg/keys/current.pub usr/bin usr/tests usr/init $(UPROGS) $(if $(X11_SERVER),usr/x11/fonts/DejaVuSansMono.ttf usr/x11/fonts/NOTICE) $(X11_SERVER) $(X11_APPS) $(X11_UPSTREAM) $(X11_STARTX) $(X11_XINITRC) $(X11_XSERVERRC) $(FVWM_PROGRAM) $(XTERM_PROGRAM) $(WM_RELEASE_PROGRAMS) $(WM_RELEASE_DATA) $(X11_LOCALE_FILES) $(VI_PROGRAM) $(NVI_PROGRAM) $(TOP_PROGRAM) $(if $(TOP_PROGRAM),usr/top/COPYING) $(if $(X11_SERVER),$(BUILD)/x11/NOTICES) $(BUILD)/LICENSE Makefile
	$(call quiet,ROOTFS,$@)
	$(Q)set -e; \
	printf '%s  %s\n' c894111d34016f08a9a6225f9c7c9e4540828deac3d69e7f5743daad160e526c rootfs/etc/pkg/keys/current.pub | sha256sum -c - >/dev/null; \
	test -z "$$(find rootfs ! -type d ! -type f -print)" || { \
		echo 'rootfs must contain only files and directories' >&2; exit 1; \
	}; \
	rm -rf '$@.tmp'; \
	mkdir -p '$@.tmp/bin'; \
	cp -RP rootfs/. '$@.tmp/'; \
	find '$@.tmp' -name .keep -type f -exec rm {} +; \
	for file in $(ROOTFS_TEXT); do \
		sed '1{/^# Project9 contributions are under ISC/d;}' "$$file" > "$@.tmp/$${file#rootfs/}"; \
	done; \
	cp $(UPROGS) '$@.tmp/bin/'; \
	cp '$(BUILD)/shell-legacy/pksh' '$@.tmp/bin/pksh-legacy'; \
	$(if $(filter ext2,$(FILESYSTEM)),cp '$(BUILD)/shell-oksh/pksh' '$@.tmp/bin/oksh',:); \
	mkdir -p '$@.tmp/usr/share/doc/oksh'; \
	cp $(OKSH_DOCS) usr/oksh/smoke.sh usr/oksh/NOTICES '$@.tmp/usr/share/doc/oksh/'; \
	ln -s pksh '$@.tmp/bin/sh'; \
	ln -s pax '$@.tmp/bin/tar'; \
	ln -s halt '$@.tmp/bin/poweroff'; \
	$(if $(X11_SERVER),mkdir -p '$@.tmp/usr/X11/bin' && cp '$(X11_SERVER)' $(X11_APPS) $(X11_UPSTREAM) $(X11_STARTX) $(FVWM_PROGRAM) $(XTERM_PROGRAM) '$@.tmp/usr/X11/bin/' && mkdir -p '$@.tmp/usr/X11/share' && cp -R '$(X11_LOCALE)' '$@.tmp/usr/X11/share/locale' && cp usr/x11/vendor/tinyx/COPYING '$(BUILD)/x11/NOTICES' '$@.tmp/usr/X11/' && mkdir -p '$@.tmp/usr/share/fonts/truetype' && cp usr/x11/fonts/DejaVuSansMono.ttf usr/x11/fonts/NOTICE '$@.tmp/usr/share/fonts/truetype/',:); \
	$(if $(WM_RELEASE_PROGRAMS),$(PYTHON) usr/x11/windowmaker/stage.py '$@.tmp' '$(BUILD)/windowmaker',:); \
	$(if $(X11_XINITRC),mkdir -p '$@.tmp/etc/X11/xinit' && \
	  cp '$(X11_XINITRC)' '$@.tmp/etc/X11/xinit/xinitrc' && \
	  cp '$(X11_XINITRC)' '$@.tmp/root/.xinitrc' && \
	  cp '$(X11_XSERVERRC)' '$@.tmp/etc/X11/xinit/xserverrc',:); \
	$(if $(VI_PROGRAM),mkdir -p '$@.tmp/usr/bin' '$@.tmp/usr/share/doc/neatvi' && cp '$(VI_PROGRAM)' '$@.tmp/usr/bin/neatvi' && cp usr/editors/neatvi/LICENSE '$@.tmp/usr/share/doc/neatvi/',:); \
	$(if $(NVI_PROGRAM),cp '$(NVI_PROGRAM)' '$@.tmp/usr/bin/nvi' && ln -s nvi '$@.tmp/usr/bin/vi' && ln -s nvi '$@.tmp/usr/bin/ex' && ln -s nvi '$@.tmp/usr/bin/view' && mkdir -p '$@.tmp/usr/share/doc/nvi' && cp usr/editors/nvi/vendor/nvi2-2.2.2/LICENSE usr/editors/nvi/DB-LICENSES '$@.tmp/usr/share/doc/nvi/' && cp usr/editors/nvi/vendor/nvi2-2.2.2/man/vi.1 '$@.tmp/usr/share/man/nvi.1' && cp usr/editors/nvi/vendor/nvi2-2.2.2/man/vi.1 '$@.tmp/usr/share/man/vi.1' && cp usr/editors/nvi/vendor/nvi2-2.2.2/man/vi.1 '$@.tmp/usr/share/man/ex.1' && cp usr/editors/nvi/vendor/nvi2-2.2.2/man/vi.1 '$@.tmp/usr/share/man/view.1',:); \
	$(if $(TOP_PROGRAM),mkdir -p '$@.tmp/usr/bin' '$@.tmp/usr/share/doc/top' && cp '$(TOP_PROGRAM)' '$@.tmp/usr/bin/top' && cp usr/top/COPYING '$@.tmp/usr/share/doc/top/',:); \
	cp '$(BUILD)/LICENSE' '$@.tmp/LICENSE'; \
	rm -rf '$@'; \
	mv '$@.tmp' '$@'

$(BUILD)/LICENSE: LICENSE Documentation/V6-license.txt Documentation/Spleen-license.txt Documentation/FreeBSD-BTX-license.txt Documentation/NetBSD-LICENSES.txt Documentation/Realtek-LICENSE.txt usr/crypto/jitterentropy/NOTICE.bsd
	$(Q)mkdir -p $(@D)
	$(call quiet,TEXT,$@)
	$(Q)cat $^ > $@

# rebuild the factory when its geometry changes
$(BUILD)/root-options: .force
	$(Q)mkdir -p $(@D)
	$(Q)printf '%s %s\n' '$(ROOT_MIB)' '$(ROOT_BLOCK)$(if $(filter ext2,$(FILESYSTEM)),+journal)' > "$@.tmp"
	$(Q)if cmp -s "$@" "$@.tmp"; then rm "$@.tmp"; else mv "$@.tmp" "$@"; fi

$(BUILD)/fs.factory.img: $(ROOTFS) tools/osimage.py tools/legacyimage.py tools/p9journal.py $(BUILD)/root-options $(LEGACY_CHECK)
	$(call quiet,MKFS,$@)
	$(Q)$(ROOT_IMAGE) --stage "$(ROOTFS)" "$@"

ifeq ($(FILESYSTEM),xv6-fs)
$(DEFAULT_FS): | $(BUILD)/fs.factory.img
	$(call quiet,COPY,$@)
	$(Q)cp "$(BUILD)/fs.factory.img" "$@"
else
$(DEFAULT_FS): $(BOOT_IMAGE) tools/installimage.py tools/p9journal.py | $(BUILD)/fs.factory.img
	$(call quiet,IMAGE,$@)
	$(Q)if [ -f "$@" ]; then \
	  $(PYTHON) tools/installimage.py --require-journal --refresh "$@" "$(BOOT_IMAGE)"; \
	else $(PYTHON) tools/installimage.py "$@" "$(BOOT_IMAGE)" "$(BUILD)/fs.factory.img"; fi
endif

# the universal image also supports ram rescue
.PHONY: live-image
ifeq ($(FILESYSTEM),ext2)
live-image: $(DEFAULT_FS)
	@echo "Use $(DEFAULT_FS) for disk and direct live boot or RAM rescue (128 MiB image limit)."
else
live-image:
	@echo "live-image requires FILESYSTEM=ext2" >&2; exit 1
endif

.PHONY: check-native-journal
check-native-journal:
	$(Q)mkdir -p $(BUILD)
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -Werror -idirafter include tools/journal-test.c fs/ext2/journal.c -o $(BUILD)/journal-test
	$(Q)$(BUILD)/journal-test
	$(Q)$(PYTHON) tools/journal-test.py

.PHONY: check-boot-root
check-boot-root:
	$(Q)mkdir -p $(BUILD)
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -Werror -Iinclude -Iboot/pc \
	  tools/boot-root-test.c boot/pc/kernel.c -o $(BUILD)/boot-root-test
	$(Q)$(BUILD)/boot-root-test
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -Werror -ffunction-sections -fdata-sections -Iinclude -Iboot/pc tools/e820-test.c boot/pc/hardware.c -Wl,--gc-sections -o $(BUILD)/e820-test
	$(Q)$(BUILD)/e820-test
	$(Q)$(PYTHON) tools/installimage-test.py

.PHONY: check-usb-storage
check-usb-storage:
	$(Q)mkdir -p $(BUILD)
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -Wno-sign-compare -fno-builtin -ffunction-sections -fdata-sections -Iinclude tools/usb-storage-test.c -Wl,--gc-sections -o $(BUILD)/usb-storage-test
	$(Q)$(BUILD)/usb-storage-test
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -Wno-sign-compare -fno-builtin -ffunction-sections -fdata-sections -Iinclude tools/root-storage-test.c -Wl,--gc-sections -o $(BUILD)/root-storage-test
	$(Q)$(BUILD)/root-storage-test

.PRECIOUS: $(BUILD)/%.o $(BUILD)/user/%.o
.SECONDARY: $(ULIB)
-include $(shell test ! -d $(PROFILE) || find $(PROFILE) -path '$(PROFILE)/legacy' -prune -o -name '*.d' -print)

clean:
	$(call quiet,CLEAN,$(BUILD))
	$(Q)find "$(PROFILE)" -mindepth 1 -maxdepth 1 ! -name "$(notdir $(DEFAULT_FS))" \
	  ! -name project9.json ! -name "$(notdir $(DEFAULT_FS)).reset-backup" $(if $(filter xv6-fs,$(FILESYSTEM)),,! -name legacy) \
	  -exec rm -rf {} + 2>/dev/null || test ! -d "$(PROFILE)"

full-clean:
	$(call quiet,CLEAN,build release)
	$(Q)rm -rf build release

$(BUILD)/bin/[: $(BUILD)/bin/test
	$(call quiet,COPY,$@)
	$(Q)cp $< '$@'

PKSH ?= legacy
ifeq ($(filter $(PKSH),legacy oksh),)
$(error PKSH must be legacy or oksh)
endif

SHOBJ := $(patsubst %.c,$(BUILD)/%.o,$(wildcard usr/shell/*.c))
$(SHOBJ) $(filter %.o,$(ULIB)) $(PAGER): private CFLAGS += -fstack-protector-strong -mstack-protector-guard=global
$(BUILD)/shell-legacy/pksh: $(BUILD)/user/pksh.o $(SHOBJ) $(ULIB) usr/lib/user.ld
	$(Q)mkdir -p $(@D)
	$(call quiet,LD,$@)
	$(Q)$(SMALL_LINK) -s -T usr/lib/user.ld -o $@ $(filter %.o,$^)

$(BUILD)/shell-selection: .force
	$(Q)mkdir -p $(@D)
	$(Q)printf '%s\n' '$(PKSH)' > $@.tmp
	$(Q)if cmp -s $@.tmp $@; then rm $@.tmp; else mv $@.tmp $@; fi

$(BUILD)/bin/pksh: $(BUILD)/shell-$(PKSH)/pksh $(BUILD)/shell-selection
	$(Q)mkdir -p $(@D)
	$(call quiet,COPY,$@)
	$(Q)cp $< $@

# forktest supplies its own small printf
$(BUILD)/bin/forktest: $(BUILD)/user/forktest.o $(filter-out %/printf.o %/umalloc.o %/execpath.o,$(ULIB)) usr/lib/user.ld
	$(Q)mkdir -p $(@D)
	$(call quiet,LD,$@)
	$(Q)$(SMALL_LINK) -s -T usr/lib/user.ld -o $@ $(filter %.o,$^)


SDK := $(BUILD)/sdk
SDK_PUBLIC := $(shell find usr/libc/include -type f) $(addprefix usr/curses/openbsd/,curses.h term.h ncurses_dll.h unctrl.h termcap.h)
SDK_NATIVE := procinfo.h random.h p9pf.h ip4.h ip4wire.h dnswire.h dhcpwire.h netdev.h local.h reboot.h cpufeatures.h param.h p9records.h syscall.h fcntl.h devices.h ioctl.h p9abi.h signal.h wait.h
SDK_INPUT := $(wildcard usr/libc/*.c)
SDK_OBJECTS := $(patsubst usr/libc/%.c,$(BUILD)/usr/libc/%.o,$(SDK_INPUT)) $(BUILD)/usr/libc/sigjmp.o
SDK_LEGACY := $(addprefix $(BUILD)/usr/lib/,env.o termios.o umalloc.o setjmp.o usys.o)
SDK_VENDOR := usr/libc/vendor/netbsd
SDK_NETBSD_C := $(filter-out %/bcopy.c %/memcpy.c,$(wildcard $(SDK_VENDOR)/string/*.c $(SDK_VENDOR)/stdlib/*.c)) \
  $(filter-out %/engine.c,$(wildcard $(SDK_VENDOR)/regex/*.c))
SDK_NETBSD_C += $(wildcard $(SDK_VENDOR)/gdtoa/*.c $(SDK_VENDOR)/libm/*.c $(SDK_VENDOR)/stdio/*.c $(SDK_VENDOR)/time/*.c)
SDK_NETBSD_S := $(wildcard $(SDK_VENDOR)/libm/*.S)
SDK_NETBSD := $(patsubst usr/libc/%.c,$(BUILD)/usr/libc/%.o,$(SDK_NETBSD_C)) \
  $(patsubst usr/libc/%.S,$(BUILD)/usr/libc/%.o,$(SDK_NETBSD_S))
SDK_CFLAGS = -nostdinc -I$(SDK)/include -isystem $(shell $(CC) -print-file-name=include) \
  $(filter-out -Iinclude -mgeneral-regs-only,$(CFLAGS)) -ffunction-sections -fdata-sections \
  -fstack-protector-strong -mstack-protector-guard=global
SDK_COMPAT := $(shell find usr/libc/compat -type f)

SDK_FILES := $(SDK)/libc.a $(SDK)/libm.a $(SDK)/crt0.o $(SDK)/user.ld $(SDK)/NetBSD-LICENSES.txt

$(SDK)/include/.ready: $(SDK_PUBLIC) $(addprefix include/,$(SDK_NATIVE)) include/termios.h include/setjmp.h
	$(Q)mkdir -p $(SDK)/include/project9
	$(Q)cp -R usr/libc/include/. $(SDK)/include/
	$(Q)cp $(addprefix usr/curses/openbsd/,curses.h term.h ncurses_dll.h unctrl.h termcap.h) $(SDK)/include/
	$(Q)cp $(addprefix include/,$(SDK_NATIVE)) $(SDK)/include/project9/
	$(Q)cp include/termios.h include/setjmp.h $(SDK)/include/
	$(Q)touch $@

$(BUILD)/usr/libc/memcpy.o: SDK_CFLAGS += -mgeneral-regs-only
$(BUILD)/usr/libc/%.o: usr/libc/%.c $(SDK)/include/.ready
	$(Q)mkdir -p $(@D)
	$(call quiet,CC,$@)
	$(Q)$(CC) $(SDK_CFLAGS) -c -o $@ $<

$(BUILD)/usr/libc/sigjmp.o: usr/libc/sigjmp.S
	$(Q)mkdir -p $(@D)
	$(Q)$(CC) $(CFLAGS) -c -o $@ $<

$(SDK)/crt0.o: usr/libc/crt0.S
	$(Q)mkdir -p $(@D)
	$(call quiet,AS,$@)
	$(Q)$(CC) $(CFLAGS) -c -o $@ $<

$(SDK)/user.ld: usr/lib/user.ld
	$(Q)mkdir -p $(@D)
	$(Q)cp $< $@

$(SDK)/NetBSD-LICENSES.txt: Documentation/NetBSD-LICENSES.txt
	$(Q)mkdir -p $(@D)
	$(Q)cp $< $@

$(SDK)/libc.a: $(SDK_OBJECTS) $(SDK_NETBSD) $(SDK_LEGACY)
$(SDK)/libm.a: $(BUILD)/usr/libc/math.o $(BUILD)/usr/libc/fp_decomp.o $(filter $(BUILD)/usr/libc/vendor/netbsd/libm/%,$(SDK_NETBSD))

$(SDK)/libc.a $(SDK)/libm.a:
	$(Q)mkdir -p $(@D)
	$(call quiet,AR,$@)
	$(Q)rm -f $@
	$(Q)$(AR) rcs $@ $^

$(BUILD)/usr/libc/vendor/%.o: usr/libc/vendor/%.c $(SDK)/include/.ready $(SDK_COMPAT)
	$(Q)mkdir -p $(@D)
	$(call quiet,CC,$@)
	$(Q)$(CC) $(SDK_CFLAGS) -Iusr/libc/compat -Os -fexcess-precision=standard -c -o $@ $<

SDK_GDTOA_FLAGS := -D__HAVE_LONG_DOUBLE -DNO_FENV_H -DHonor_FLT_ROUNDS -DTrust_FLT_ROUNDS
SDK_TIME_FLAGS := -include usr/libc/compat/tz_utc.h -DP9_TIME32 -DMKTIME_MIGHT_OVERFLOW=1 \
  -DSUPPORT_POSIX2008=1 -DNETBSD_INSPIRED=1 -DHAVE_STRFTIME_L=0

$(BUILD)/usr/libc/vendor/netbsd/gdtoa/%.o: SDK_CFLAGS += $(SDK_GDTOA_FLAGS)
$(BUILD)/usr/libc/vendor/netbsd/libm/%.o: SDK_CFLAGS += -DNO_FPSETPREC
$(BUILD)/usr/libc/vendor/netbsd/time/%.o: SDK_CFLAGS += $(SDK_TIME_FLAGS)

$(BUILD)/usr/libc/vendor/%.o: usr/libc/vendor/%.S $(SDK_COMPAT)
	$(Q)mkdir -p $(@D)
	$(call quiet,AS,$@)
	$(Q)$(CC) $(ASFLAGS) -Iusr/libc/compat -c -o $@ $<

-include $(SDK_OBJECTS:.o=.d) $(SDK_NETBSD:.o=.d)


ifeq ($(FILESYSTEM),xv6-fs)
SDK_TEST_DISK := $(BUILD)/libc-test.img
else
SDK_TEST_DISK := $(BUILD)/libc-install.img
$(BUILD)/libc-install.img: $(BOOT_IMAGE) $(BUILD)/libc-test.img tools/installimage.py
	$(call quiet,IMAGE,$@)
	$(Q)$(PYTHON) tools/installimage.py "$@" "$(BOOT_IMAGE)" "$(BUILD)/libc-test.img"
endif

NETBSD_TESTS := $(addprefix $(BUILD)/,bsdregex bsdnumber bsdtime bsdextra)
SDK_TESTS := $(BUILD)/libctest $(BUILD)/netcheck $(NETBSD_TESTS)

$(addsuffix .o,$(NETBSD_TESTS)): $(BUILD)/%.o: usr/libc/tests/%.c usr/libc/tests/netbsdtest.h
$(BUILD)/libctest.o: usr/libc/tests/smoke.c
$(BUILD)/netcheck.o: usr/libc/tests/netcheck.c

$(addsuffix .o,$(SDK_TESTS)): $(SDK)/include/.ready
	$(call quiet,CC,$@)
	$(Q)$(CC) $(SDK_CFLAGS) -Os -c -o $@ $(filter %.c,$^)

$(BUILD)/bsdnumber: $(SDK)/libm.a

$(SDK_TESTS): %: %.o $(SDK)/crt0.o $(SDK)/libc.a $(SDK)/user.ld
	$(call quiet,LD,$@)
	$(Q)$(SMALL_LINK) -s --gc-sections -T $(SDK)/user.ld -o $@ $(SDK)/crt0.o $< $(filter $(SDK)/libm.a,$^) $(SDK)/libc.a

$(BUILD)/libc-test.img: $(ROOTFS) tools/osimage.py tools/legacyimage.py tools/p9journal.py $(BUILD)/root-options $(LEGACY_CHECK) $(SDK_TESTS) usr/libc/tests/netbsdtest
	$(call quiet,MKFS,$@)
	$(Q)rm -rf $(BUILD)/libc-test-root
	$(Q)cp -R $(ROOTFS) $(BUILD)/libc-test-root
	$(Q)cp $(SDK_TESTS) usr/libc/tests/netbsdtest $(BUILD)/libc-test-root/bin/
	$(Q)$(ROOT_IMAGE) --stage "$(BUILD)/libc-test-root" "$@"

$(BUILD)/userhash.o: kernel/sha256.c
	$(Q)mkdir -p $(@D)
	$(call quiet,CC,$@)
	$(Q)$(CC) $(CFLAGS) -c -o $@ $<

$(BUILD)/bin/sha256: $(BUILD)/userhash.o

include usr/x11/build.mk
include usr/x11/fvwm/build.mk
include usr/x11/xterm/build.mk
include usr/x11/apps/build.mk
include usr/x11/windowmaker/build.mk
include usr/curses/openbsd-build.mk
include usr/crypto/build.mk
include usr/crypto/jitterentropy/build.mk
include usr/duktape/build.mk
include usr/netsurf/build.mk
include usr/netsurf/deps/build.mk
include usr/pkg/build.mk
include usr/netsurf/core/build.mk
include usr/netsurf/deps/openssl.mk
include usr/netsurf/deps/curl.mk
include usr/netsurf/browser/p9-build.mk

ifeq ($(FILESYSTEM),ext2)
$(BUILD)/usr/install/main.o: usr/install/main.c usr/install/sets.h include/diskctl.h include/p9hostname.h include/p9newfs.h include/rfs.h include/ip4wire.h $(SDK)/include/.ready $(wildcard usr/curses/openbsd/*.h)
	$(Q)mkdir -p $(@D)
	$(call quiet,CC,$@)
	$(Q)$(CC) $(SDK_CFLAGS) -Os -c -o $@ $<

$(BUILD)/bin/install: $(BUILD)/usr/install/main.o $(SDK)/crt0.o $(SDK)/libcurses.a $(SDK)/libc.a $(SDK)/user.ld
	$(Q)mkdir -p $(@D)
	$(call quiet,LD,$@)
	$(Q)$(SMALL_LINK) -s --gc-sections -T $(SDK)/user.ld -o $@ $(SDK)/crt0.o $< $(SDK)/libcurses.a $(SDK)/libc.a
endif
include usr/top/build.mk

include usr/editors/build.mk

OKSH_DIR := usr/oksh/vendor/oksh-7.9
OKSH_C := $(filter-out $(OKSH_DIR)/siglist.c,$(wildcard $(OKSH_DIR)/*.c))
OKSH_OBJ := $(patsubst $(OKSH_DIR)/%.c,$(BUILD)/oksh/%.o,$(OKSH_C))
OKSH_HEADERS := $(wildcard $(OKSH_DIR)/*.h usr/oksh/compat/*.h usr/oksh/compat/sys/*.h)
OKSH_DOCS := $(addprefix $(OKSH_DIR)/,LEGAL CONTRIBUTORS README.md README.pdksh ksh.1 oksh.1 sh.1)
$(BUILD)/oksh/%.o: $(OKSH_DIR)/%.c $(OKSH_HEADERS) $(SDK)/include/.ready
	$(Q)mkdir -p $(@D)
	$(call quiet,CC,$@)
	$(Q)$(CC) $(SDK_CFLAGS) -Os -Iusr/oksh/compat -U__linux__ -U__linux -Ulinux -D__project9__ -DEMACS -DVI -Werror -c -o $@ $<

$(BUILD)/shell-oksh/pksh: $(OKSH_OBJ) $(SDK)/crt0.o $(SDK)/libcurses.a $(SDK)/libc.a $(SDK)/user.ld
	$(Q)mkdir -p $(@D)
	$(call quiet,LD,$@)
	$(Q)$(SMALL_LINK) -s --gc-sections -T $(SDK)/user.ld -o $@ $(SDK)/crt0.o $(OKSH_OBJ) $(SDK)/libcurses.a $(SDK)/libc.a

-include $(OKSH_OBJ:.o=.d)

$(ROOTFS): $(BUILD)/shell-legacy/pksh $(if $(filter ext2,$(FILESYSTEM)),$(BUILD)/shell-oksh/pksh) $(OKSH_DOCS) usr/oksh/smoke.sh usr/oksh/NOTICES

.PHONY: check-oksh
check-oksh: $(BUILD)/shell-oksh/pksh
	$(Q)$(PYTHON) tools/oksh-test.py


.PHONY: .build .force release clean full-clean
.build: $(BOOT_IMAGE) $(DEFAULT_FS) $(SDK_FILES) $(if $(filter 1,$(SDK_TEST)),$(SDK_TEST_DISK))

RELEASEDIR ?= release/dev
ifeq ($(FILESYSTEM),ext2)
release: $(SDK_FILES) $(BOOT_IMAGE) $(ROOTFS)
	$(call quiet,RELEASE,$(RELEASEDIR))
	$(Q)$(PYTHON) tools/release.py "$(RELEASEDIR)" --stage "$(BUILD)" --boot "$(BOOT_IMAGE)" --size "$(ROOT_MIB)" --block "$(ROOT_BLOCK)" --mke2fs "$(MKE2FS)" --debugfs "$(DEBUGFS)" --e2fsck "$(E2FSCK)"
else
release:
	$(Q)$(MAKE) ARCH=i386 FILESYSTEM=ext2 RELEASEDIR="$(RELEASEDIR)" release
endif

.PHONY: check-pksh
check-pksh:
	$(Q)mkdir -p $(BUILD)
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -Werror -fno-builtin -Iinclude -Iusr/shell \
	  -Dread=p9_test_read -Dwrite=p9_test_write -Dprintf=p9_test_printf \
	  -Dgetuid=p9_test_getuid -Dioctl=p9_test_ioctl \
	  -Dtcgetattr=p9_test_tcgetattr -Dtcsetattr=p9_test_tcsetattr \
	  tools/pksh-edit-test.c usr/shell/edit.c -o $(BUILD)/pksh-edit-test
	$(Q)$(BUILD)/pksh-edit-test
	@echo 'PKSH EDITOR HOST TESTS PASSED'
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -Werror -fno-builtin -Iinclude -Iusr/shell \
	  -Dopen=p9_test_open -Dclose=p9_test_close -Dread=p9_test_read -Dgetuid=p9_test_getuid \
	  tools/pksh-prompt-test.c usr/shell/prompt.c -o $(BUILD)/pksh-prompt-test
	$(Q)$(BUILD)/pksh-prompt-test
	@echo 'PKSH HOSTNAME AND CUSTOM PROMPT TESTS PASSED'
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -Werror -fno-builtin -Iinclude -Iusr/shell \
	  -Dopen=p9_test_open -Dclose=p9_test_close -Dread=p9_test_read -Dwrite=p9_test_write \
	  -Dgetuid=p9_test_getuid -Dumask=p9_test_umask -Dlseek=p9_test_lseek \
	  tools/pksh-history-test.c usr/shell/history.c -o $(BUILD)/pksh-history-test
	$(Q)$(BUILD)/pksh-history-test
	@echo 'PKSH HISTORY HOST TESTS PASSED'

.PHONY: check-pksh-interpreter
check-pksh-interpreter:
	$(Q)HOSTCC="$(HOSTCC)" $(PYTHON) tools/pksh-interpreter-test.py

.PHONY: check-new-userland
check-new-userland:
	$(Q)HOSTCC="$(HOSTCC)" $(PYTHON) tools/new-userland-test.py

.PHONY: check-pax check-pksh-tilde
check-pax: $(SDK_FILES) $(BOOT_IMAGE) $(ROOTFS)
	$(Q)$(HOSTCC) -O2 -fno-builtin -Iinclude -Dstat=p9_test_stat \
	  -Dreadlink=p9_test_readlink -Dmkdir=p9_test_mkdir -Dchmod=p9_test_chmod \
	  -Dsymlink=p9_test_symlink -Dopen=p9_test_open -Dprintf=p9_test_printf \
	  -Dwrite=p9_test_write -c usr/bin/pax.c -o $(BUILD)/pax-host.o
	$(Q)$(HOSTCC) -O2 -idirafter include tools/pax-test.c $(BUILD)/pax-host.o -o $(BUILD)/pax-test
	$(Q)$(PYTHON) tools/pax-links-test.py $(BUILD)/pax-test
	$(Q)$(PYTHON) tools/pax-test.py $(BUILD) $(BUILD)/pax-test

check-pksh-tilde:
	$(Q)mkdir -p $(BUILD)
	$(Q)$(HOSTCC) -O2 -fno-builtin -Iinclude -Iusr/shell -Dprintf=p9_test_printf \
	  -c usr/shell/vars.c -o $(BUILD)/pksh-vars-host.o
	$(Q)$(HOSTCC) -O2 -fno-builtin -Iinclude -Iusr/shell -c usr/shell/scan.c -o $(BUILD)/pksh-scan-host.o
	$(Q)$(HOSTCC) -O2 -idirafter include tools/pksh-tilde-test.c $(BUILD)/pksh-scan-host.o $(BUILD)/pksh-vars-host.o -o $(BUILD)/pksh-tilde-test
	$(Q)$(BUILD)/pksh-tilde-test

.PHONY: check-large-storage
check-large-storage:
	$(Q)mkdir -p $(BUILD)
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -Wno-sign-compare -fno-builtin -ffunction-sections -fdata-sections -Iinclude tools/install-auth-test.c -Wl,--gc-sections -o $(BUILD)/install-auth-test
	$(Q)$(BUILD)/install-auth-test
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -Werror -idirafter include tools/journal-high-test.c fs/ext2/journal.c -o $(BUILD)/journal-high-test
	$(Q)$(BUILD)/journal-high-test
	$(Q)HOSTCC="$(HOSTCC)" $(PYTHON) tools/large-storage-test.py

.PHONY: check-ahci-dma
check-ahci-dma:
	$(Q)mkdir -p $(BUILD)
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -Wno-sign-compare -fno-builtin -ffunction-sections -fdata-sections -Iinclude tools/ahci-dma-test.c -Wl,--gc-sections -o $(BUILD)/ahci-dma-test
	$(Q)$(BUILD)/ahci-dma-test

.PHONY: check-ext2-buffer
check-ext2-buffer:
	$(Q)mkdir -p $(BUILD)
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -Wno-sign-compare -fno-builtin -ffunction-sections -fdata-sections -idirafter include tools/ext2-buffer-test.c fs/ext2/journal.c -Wl,--gc-sections -o $(BUILD)/ext2-buffer-test
	$(Q)$(BUILD)/ext2-buffer-test

.PHONY: check-x11-cleanup check-x11-console check-netping
check-x11-console:
	$(Q)HOSTCC="$(HOSTCC)" $(PYTHON) tools/x11-console-test.py

.PHONY: check-init-services
check-init-services:
	$(Q)mkdir -p $(BUILD)
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -Werror -fno-builtin -ffunction-sections -fdata-sections -iquote include tools/init-services-test.c -Wl,--gc-sections -o $(BUILD)/init-services-test
	$(Q)$(BUILD)/init-services-test

check-x11-cleanup:
	$(Q)mkdir -p $(BUILD)
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -fno-builtin -ffunction-sections -fdata-sections -Iinclude tools/x11-cleanup-test.c -Wl,--gc-sections -o $(BUILD)/x11-cleanup-test
	$(Q)$(BUILD)/x11-cleanup-test

check-netping:
	$(Q)mkdir -p $(BUILD)
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -fno-builtin -ffunction-sections -fdata-sections -Iinclude tools/netping-test.c -Wl,--gc-sections -o $(BUILD)/netping-test
	$(Q)$(BUILD)/netping-test

# network utilities use the public socket and resolver interfaces
NET_PROGS := $(addprefix $(BUILD)/bin/,pfctl dhclient ifconfig route ping host nc httpget netstart netstat wget traceroute ftp)
$(NET_PROGS): $(BUILD)/bin/%: $(BUILD)/netuser/%.o $(SDK)/crt0.o $(SDK)/libc.a $(SDK)/user.ld
	$(call quiet,LD,$@)
	$(Q)mkdir -p $(@D)
	$(Q)$(SMALL_LINK) -s --gc-sections -T $(SDK)/user.ld -o $@ $(SDK)/crt0.o $< $(SDK)/libc.a
$(BUILD)/netuser/%.o: usr/bin/%.c $(SDK)/include/.ready
	$(Q)mkdir -p $(@D)
	$(call quiet,CC,$@)
	$(Q)$(CC) $(SDK_CFLAGS) -c -o $@ $<
-include $(patsubst $(BUILD)/bin/%,$(BUILD)/netuser/%.d,$(NET_PROGS))

.PHONY: check-ipv4
check-ipv4:
	$(Q)mkdir -p $(BUILD)
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -fno-builtin -Iinclude tools/ip4-test.c -o $(BUILD)/ip4-test
	$(Q)$(BUILD)/ip4-test
	$(Q)$(HOSTCC) -O2 -Wall -Wextra tools/network-wire-test.c -o $(BUILD)/network-wire-test
	$(Q)$(BUILD)/network-wire-test

.PHONY: check-netclient
check-netclient:
	$(Q)HOSTCC="$(HOSTCC)" $(PYTHON) tools/netclient-test.py

.PHONY: check-clock
check-clock:
	$(Q)mkdir -p $(BUILD)
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -Wno-sign-compare -fno-builtin -ffunction-sections -fdata-sections -Iinclude tools/clock-test.c -Wl,--gc-sections -o $(BUILD)/clock-test
	$(Q)$(BUILD)/clock-test

.PHONY: check-console-escape check-neatvi-terminal check-resource
check-console-escape:
	$(Q)mkdir -p $(BUILD)
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -Wno-sign-compare tools/console-escape-test.c -o $(BUILD)/console-escape-test
	$(Q)$(BUILD)/console-escape-test

check-neatvi-terminal: check-console-escape
	$(Q)$(HOSTCC) -O2 -include tools/neatvi-host-compat.h usr/editors/neatvi/*.c -o $(BUILD)/vi-host
	$(Q)$(PYTHON) tools/neatvi-terminal-test.py $(BUILD)/console-escape-test $(BUILD)/vi-host

check-resource: $(SDK)/include/.ready
	$(Q)mkdir -p $(BUILD)
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -Wno-sign-compare -fno-builtin -ffunction-sections -fdata-sections -Iinclude tools/resource-test.c -Wl,--gc-sections -o $(BUILD)/resource-test
	$(Q)$(BUILD)/resource-test
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -Werror -fno-builtin -ffunction-sections -fdata-sections -I$(SDK)/include -Derrno=p9_test_errno -Dgetrlimit=p9_test_getrlimit -Dsetrlimit=p9_test_setrlimit -Dgetrusage=p9_test_getrusage -Dgetdtablesize=p9_test_getdtablesize tools/resource-libc-test.c usr/libc/resource.c -Wl,--gc-sections -o $(BUILD)/resource-libc-test
	$(Q)$(BUILD)/resource-libc-test
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -Wno-sign-compare -Wno-int-to-pointer-cast -Wno-pointer-to-int-cast -fno-builtin -ffunction-sections -fdata-sections -Iinclude tools/fddup-test.c kernel/fdtable.c kernel/pledge.c -Wl,--gc-sections -o $(BUILD)/fddup-test
	$(Q)$(BUILD)/fddup-test
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -Werror -Wno-sign-compare -fno-builtin -ffunction-sections -fdata-sections -Iinclude tools/filepool-test.c -Wl,--gc-sections -o $(BUILD)/filepool-test
	$(Q)$(BUILD)/filepool-test
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -Werror -Wno-sign-compare -fno-builtin -Iinclude tools/procpool-test.c kernel/procpool.c -o $(BUILD)/procpool-test
	$(Q)$(BUILD)/procpool-test
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -Werror -Wno-sign-compare -fno-builtin -Iinclude tools/cred-test.c kernel/cred.c -o $(BUILD)/cred-test
	$(Q)$(BUILD)/cred-test
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -Werror -Wno-sign-compare -fno-builtin -ffunction-sections -fdata-sections -Iinclude tools/inodepool-test.c -Wl,--gc-sections -o $(BUILD)/inodepool-test
	$(Q)$(BUILD)/inodepool-test

.PHONY: check-libc-string
check-libc-string:
	$(Q)mkdir -p $(BUILD)
	$(Q)$(HOSTCC) -O2 -fno-builtin -D_DEFAULT_SOURCE -Dstrlcat=p9_strlcat -Dstrnlen=p9_strnlen -Dstrndup=p9_strndup -Dstrsep=p9_strsep -Dstrcasecmp=p9_strcasecmp -Dstrncasecmp=p9_strncasecmp tools/libc-string-test.c usr/libc/strlcat.c usr/libc/strnlen.c usr/libc/strndup.c usr/libc/strsep.c usr/libc/strcasecmp.c usr/libc/strncasecmp.c -o $(BUILD)/libc-string-test
	$(Q)$(BUILD)/libc-string-test

.PHONY: check-re check-netbsd-extra
check-re:
	$(Q)mkdir -p $(BUILD)
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -Werror tools/re-ring-test.c -o $(BUILD)/re-ring-test
	$(Q)$(BUILD)/re-ring-test
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -fno-builtin -Iinclude tools/re-driver-test.c -o $(BUILD)/re-driver-test
	$(Q)$(BUILD)/re-driver-test

check-netbsd-extra: $(BUILD)/bsdextra
	$(Q)HOSTCC="$(HOSTCC)" $(PYTHON) tools/netbsd-extra-test.py

.PHONY: check-random
check-random:
	$(Q)mkdir -p $(BUILD)
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -fno-builtin -ffunction-sections -fdata-sections -Iinclude tools/random-test.c kernel/sha256.c -Wl,--gc-sections -o $(BUILD)/random-test
	$(Q)$(BUILD)/random-test
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -fno-builtin -ffunction-sections -fdata-sections -Iinclude tools/virtio-rng-test.c -Wl,--gc-sections -o $(BUILD)/virtio-rng-test
	$(Q)$(BUILD)/virtio-rng-test
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -fno-builtin -ffunction-sections -fdata-sections -Iinclude tools/randomseed-test.c -Wl,--gc-sections -o $(BUILD)/randomseed-test
	$(Q)$(BUILD)/randomseed-test
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -I$(BEARSSL)/inc -I$(BEARSSL)/src -DBR_USE_GETENTROPY=1 -DBR_USE_URANDOM=0 -DBR_USE_WIN32_RAND=0 -DBR_RDRAND=0 tools/bearssl-entropy-test.c $(BEARSSL)/src/rand/sysrng.c -o $(BUILD)/bearssl-entropy-test
	$(Q)$(BUILD)/bearssl-entropy-test

.PHONY: check-jitterentropy
check-jitterentropy:
	$(Q)mkdir -p $(BUILD)
	$(Q)$(HOSTCC) -O0 -std=gnu11 -DJENT_BAREMETAL -DJENT_CONF_ENABLE_MOCK_TIMER -I$(JENT) -I$(JENT)/src tools/jitterentropy-test.c $(JENT_SRC) -o $(BUILD)/jitterentropy-test
	$(Q)$(BUILD)/jitterentropy-test fixed
	$(Q)$(BUILD)/jitterentropy-test

.PHONY: check-chmod
check-chmod:
	$(Q)mkdir -p $(BUILD)
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -Werror -idirafter include tools/chmod-mode-test.c -o $(BUILD)/chmod-mode-test
	$(Q)$(BUILD)/chmod-mode-test

$(BUILD)/user/chmod.o: usr/bin/chmod-mode.h

.PHONY: check-doas-policy check-xcalc
check-doas-policy:
	$(Q)mkdir -p $(BUILD)
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -Werror -idirafter include tools/doas-policy-test.c -o $(BUILD)/doas-policy-test
	$(Q)$(BUILD)/doas-policy-test
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -Werror -fno-builtin -Iinclude tools/doas-cli-test.c -o $(BUILD)/doas-cli-test
	$(Q)$(BUILD)/doas-cli-test
	@echo "doas cli tests passed"

check-xcalc:
	$(Q)mkdir -p $(BUILD)
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -Werror tools/xcalc-test.c -o $(BUILD)/xcalc-test
	$(Q)$(BUILD)/xcalc-test

.PHONY: check-gm45
check-gm45:
	$(Q)mkdir -p $(BUILD)
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -Werror -fno-builtin -DP9_GM45_HOST_TEST -ffunction-sections -fdata-sections -Iinclude tools/gm45-test.c drivers/graphics/intel/gm45.c drivers/graphics/intel/gm45-mode.c drivers/graphics/intel/gm45-ggtt.c -Wl,--gc-sections -o $(BUILD)/gm45-test
	$(Q)$(BUILD)/gm45-test
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -Werror -fno-builtin -DP9_GM45_HOST_TEST -fno-pie -no-pie -ffunction-sections -fdata-sections -Iinclude tools/gm45-native-test.c drivers/graphics/intel/gm45-mode.c drivers/graphics/intel/gm45-ggtt.c -Wl,--gc-sections -o $(BUILD)/gm45-native-test
	$(Q)$(BUILD)/gm45-native-test
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -Werror -fno-builtin -DP9_GM45_HOST_TEST -fno-pie -no-pie -Iinclude tools/gm45-ggtt-test.c drivers/graphics/intel/gm45-ggtt.c -o $(BUILD)/gm45-ggtt-test
	$(Q)$(BUILD)/gm45-ggtt-test

.PHONY: check-boot-video
check-boot-video:
	$(Q)mkdir -p $(BUILD)
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -Werror -fno-builtin -ffunction-sections -fdata-sections -Iinclude -Iboot/pc tools/boot-video-test.c boot/pc/hardware.c -Wl,--gc-sections -o $(BUILD)/boot-video-test
	$(Q)$(BUILD)/boot-video-test

.PHONY: check-fb-render
check-fb-render:
	$(Q)mkdir -p $(BUILD)
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -Werror -Wno-sign-compare -fno-builtin -ffunction-sections -fdata-sections -Iinclude tools/fb-render-test.c -Wl,--gc-sections -o $(BUILD)/fb-render-test
	$(Q)$(BUILD)/fb-render-test
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -Werror -Wno-sign-compare -fno-builtin -ffunction-sections -fdata-sections -DP9_FB_PORTABLE_PIXELS -Iinclude tools/fb-render-test.c -Wl,--gc-sections -o $(BUILD)/fb-render-portable-test
	$(Q)$(BUILD)/fb-render-portable-test

.PHONY: check-sandbox
check-sandbox:
	$(Q)mkdir -p $(BUILD)
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -Werror -fno-builtin -Iinclude tools/pledge-test.c kernel/pledge.c -o $(BUILD)/pledge-test
	$(Q)$(BUILD)/pledge-test
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -Werror -fno-builtin -Iinclude tools/usercopy-test.c mm/usercopy.c -o $(BUILD)/usercopy-test
	$(Q)$(BUILD)/usercopy-test
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -Wno-sign-compare -fno-builtin -ffunction-sections -fdata-sections -Iinclude tools/sigstate-copy-test.c -Wl,--gc-sections -o $(BUILD)/sigstate-copy-test
	$(Q)$(BUILD)/sigstate-copy-test
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -Werror -Wno-sign-compare -fno-builtin -Iinclude tools/namei-test.c -o $(BUILD)/namei-test
	$(Q)$(BUILD)/namei-test
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -Werror -Wno-sign-compare -fno-builtin -DP9_LEGACY_ROOT -Iinclude tools/namei-test.c -o $(BUILD)/namei-legacy-test
	$(Q)$(BUILD)/namei-legacy-test
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -Werror -Wno-sign-compare -fno-builtin -ffunction-sections -fdata-sections -Iinclude tools/poll-copy-test.c -Wl,--gc-sections -o $(BUILD)/poll-copy-test
	$(Q)$(BUILD)/poll-copy-test

.PHONY: check-kstack
check-kstack:
	$(Q)mkdir -p $(BUILD)
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -Werror -fno-builtin -Iinclude tools/kstack-test.c -o $(BUILD)/kstack-test
	$(Q)$(BUILD)/kstack-test

.PHONY: check-reboot
check-reboot:
	$(Q)mkdir -p $(BUILD)
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -Werror -fno-builtin -Iinclude tools/reboot-test.c kernel/reboot.c -o $(BUILD)/reboot-test
	$(Q)$(BUILD)/reboot-test
	$(Q)$(BUILD)/reboot-test reboot
	$(Q)$(BUILD)/reboot-test poweroff
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -Werror -fno-builtin -Iinclude tools/shutdown-seed-test.c -o $(BUILD)/shutdown-seed-test
	$(Q)$(BUILD)/shutdown-seed-test

.PHONY: check-exec-security
check-exec-security: $(BUILD)/libctest $(BUILD)/shell-legacy/pksh $(BUILD)/fs/sysfile.o
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -Werror -fno-builtin -Iinclude tools/exec-layout-test.c mm/exec_layout.c -o $(BUILD)/exec-layout-test
	$(Q)$(BUILD)/exec-layout-test
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -Werror -fno-builtin -Iinclude tools/unveil-test.c kernel/unveil.c kernel/pledge.c -o $(BUILD)/unveil-test
	$(Q)$(BUILD)/unveil-test
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -Werror -fno-builtin -Iinclude tools/kernel-canary-test.c kernel/stackguard.c mm/exec_layout.c -o $(BUILD)/kernel-canary-test
	$(Q)$(BUILD)/kernel-canary-test
	$(Q)$(PYTHON) tools/check-stack-protector.py $(OBJDUMP) $(BUILD)/libctest.o $(BUILD)/usr/shell/edit.o $(BUILD)/fs/sysfile.o

.PHONY: check-signal-restart
check-signal-restart:
	$(Q)mkdir -p $(BUILD)
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -Werror -fno-builtin -Iinclude tools/signal-restart-test.c kernel/sigrestart.c kernel/pledge.c -o $(BUILD)/signal-restart-test
	$(Q)$(BUILD)/signal-restart-test
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -Werror -Wno-sign-compare -fno-builtin -ffunction-sections -fdata-sections -Iinclude tools/pipe-interrupt-test.c -Wl,--gc-sections -o $(BUILD)/pipe-interrupt-test
	$(Q)$(BUILD)/pipe-interrupt-test

.PHONY: check-boot-logging
check-boot-logging:
	$(Q)mkdir -p $(BUILD)
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -Werror -Iinclude -Iboot/pc tools/boot-options-test.c boot/pc/options.c -o $(BUILD)/boot-options-test
	$(Q)$(BUILD)/boot-options-test
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -Werror -Iinclude tools/klog-test.c kernel/klog.c -o $(BUILD)/klog-test
	$(Q)$(BUILD)/klog-test
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -Werror -fno-builtin -Iinclude tools/klog-syscall-test.c kernel/klogsys.c -o $(BUILD)/klog-syscall-test
	$(Q)$(BUILD)/klog-syscall-test

.PHONY: check-rockfs
check-rockfs:
	$(Q)mkdir -p $(BUILD)
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -Wno-sign-compare -fno-builtin -ffunction-sections -fdata-sections -DTEST_ROCKFS -idirafter include tools/ext2-buffer-test.c fs/ext2/journal.c -Wl,--gc-sections -o $(BUILD)/rockfs-test
	$(Q)$(BUILD)/rockfs-test
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -Werror -DTEST_ROCKFS -idirafter include tools/journal-test.c fs/ext2/journal.c -o $(BUILD)/rockfs-journal-test
	$(Q)$(BUILD)/rockfs-journal-test
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -Werror -DTEST_ROCKFS -DTEST_BLOCKCRC -idirafter include tools/journal-test.c fs/ext2/journal.c -o $(BUILD)/rockfs-sector-journal-test
	$(Q)$(BUILD)/rockfs-sector-journal-test
	$(Q)$(PYTHON) tools/rockfs-test.py

.PHONY: check-installer-sets
check-installer-sets:
	$(Q)mkdir -p $(BUILD)
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -Werror -idirafter include tools/installer-sets-test.c -o $(BUILD)/installer-sets-test
	$(Q)$(BUILD)/installer-sets-test
	$(Q)$(HOSTCC) -O2 -fno-builtin -Iinclude -Dstat=p9_test_stat \
	  -Dreadlink=p9_test_readlink -Dmkdir=p9_test_mkdir -Dchmod=p9_test_chmod \
	  -Dsymlink=p9_test_symlink -Dopen=p9_test_open -Dprintf=p9_test_printf \
	  -Dwrite=p9_test_write -c usr/bin/pax.c -o $(BUILD)/pax-host.o
	$(Q)$(HOSTCC) -O2 -idirafter include tools/pax-test.c $(BUILD)/pax-host.o -o $(BUILD)/pax-test
	$(Q)$(PYTHON) tools/pax-links-test.py $(BUILD)/pax-test
	$(Q)$(PYTHON) tools/installer-sets-test.py $(BUILD)/pax-test

.PHONY: check-core-registers
check-core-registers:
	$(Q)mkdir -p $(BUILD)
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -Wno-sign-compare -fno-builtin -ffunction-sections -fdata-sections -Iinclude tools/core-register-test.c -Wl,--gc-sections -o $(BUILD)/core-register-test
	$(Q)$(BUILD)/core-register-test

.PHONY: check-firewall
check-firewall: check-ipv4
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -Werror tools/pfctl-test.c -o $(BUILD)/pfctl-test
	$(Q)$(BUILD)/pfctl-test
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -Wno-sign-compare -fno-builtin -ffunction-sections -fdata-sections -Iinclude tools/pf-syscall-test.c -Wl,--gc-sections -o $(BUILD)/pf-syscall-test
	$(Q)$(BUILD)/pf-syscall-test

.PHONY: check-kernel-hardening
check-kernel-hardening: check-exec-security check-resource check-core-registers
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -Werror -Iinclude tools/smep-test.c -o $(BUILD)/smep-test
	$(Q)$(BUILD)/smep-test

.PHONY: check-performance
check-performance: check-resource check-kstack check-ext2-buffer
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -Werror -fno-builtin -Iinclude tools/kmap-test.c mm/kmap.c -o $(BUILD)/kmap-test
	$(Q)$(BUILD)/kmap-test
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -Werror -fno-builtin -ffunction-sections -fdata-sections -Iinclude -Dmemcmp=p9_memcmp tools/kernel-string-test.c kernel/memcmp.c -Wl,--gc-sections -o $(BUILD)/kernel-string-test
	$(Q)$(BUILD)/kernel-string-test
