# SPDX-License-Identifier: ISC
WIDGET := usr/x11/xterm
WV := $(WIDGET)/vendor
WB := $(BUILD)/widgets
WL := libXt libXaw libXmu libXext
WH := $(WL) libSM libICE
WC := -nostdinc -isystem $(shell $(CC) -print-file-name=include) -I$(WIDGET)/compat $(foreach l,$(WH),-I$(WV)/$(l)/include -I$(WV)/$(l)/include/X11) -I$(WV)/libXmu/include/X11/Xmu $(XLC) -DPROJECT9 -DHAVE_CONFIG_H -DXT_NO_SM -include $(WIDGET)/compat/p9x.h
WO := $(patsubst $(WV)/%.c,$(WB)/%.o,$(foreach l,$(WL),$(wildcard $(WV)/$(l)/src/*.c)))
TO := $(patsubst $(WV)/%.c,$(WB)/%.o,$(wildcard $(WV)/xterm/*.c))
$(filter $(WB)/libXt/%,$(WO)): WF := -D_XOPEN_SOURCE=700 -DLIBXT_COMPILATION -DXFILESEARCHPATHDEFAULT='"/usr/X11/lib/X11/%T/%N%C%S"' -DERRORDB='"/usr/X11/lib/X11/XtErrorDB"'
$(filter $(WB)/libXaw/%,$(WO)): WF := -DOLDXAW
$(filter $(WB)/libXmu/%,$(WO)): WF := -DBITMAPDIR='"/usr/X11/share/bitmaps"'
$(TO): WF := -DOLDXAW -U__linux__
$(WO) $(TO): $(WB)/%.o: $(WV)/%.c $(XB)/include/config.h $(XB)/include/X11/Xpoll.h $(WIDGET)/compat/p9x.h $(WIDGET)/compat/xtermcfg.h $(WIDGET)/compat/p9pty.h $(WIDGET)/compat/wchar.h usr/x11/widgets.mk
	@mkdir -p $(@D)
	$(CC) $(WC) $(WF) -I$(dir $<) -c $< -o $@
WLIBS := $(addsuffix .a,$(addprefix $(WB)/,$(WL)))
define widget-library
$(WB)/$(1).a: $(filter $(WB)/$(1)/%,$(WO))
	$$(AR) rcs $$@ $$^
endef
$(foreach l,$(WL),$(eval $(call widget-library,$(l))))
APPS := xsetroot xset xmodmap xrdb xclock xeyes
AV := usr/x11/apps/vendor
AO := $(patsubst $(AV)/%.c,$(WB)/apps/%.o,$(foreach a,$(APPS),$(wildcard $(AV)/$(a)/*.c)))
$(AO): $(WB)/apps/%.o: $(AV)/%.c $(XB)/include/config.h $(XB)/include/X11/Xpoll.h $(WIDGET)/compat/p9x.h $(WIDGET)/compat/xtermcfg.h $(WIDGET)/compat/p9pty.h $(WIDGET)/compat/wchar.h usr/x11/widgets.mk
	@mkdir -p $(@D)
	$(CC) $(WC) -Iusr/x11/apps/include -I$(dir $<) -DMAXHOSTNAMELEN=64 -DOLDXAW -DHAVE_STRNCASECMP -DHAS_MKSTEMP -c $< -o $@
WDEPS := $(WLIBS) $(XB)/libX11.a $(BUILD)/root/usr/lib/crt0.o $(BUILD)/root/usr/lib/libc.a $(BUILD)/root/usr/lib/libm.a user/user.ld
$(WB)/bin/xterm: $(TO) $(WDEPS) $(WB)/native.o
	@mkdir -p $(@D)
	$(LD) -m elf_x86_64 -nostdlib --gc-sections -T user/user.ld -o $@.symbols $(filter %.o,$^) --start-group $(filter %.a,$^) --end-group
	$(OBJCOPY) --strip-all $@.symbols $@
$(WB)/native.o: $(WIDGET)/compat/native.c $(WIDGET)/compat/p9x.h $(WIDGET)/compat/wchar.h
	@mkdir -p $(@D)
	$(CC) $(WC) -c $< -o $@
define app-rule
$(WB)/bin/$(1): $(filter $(WB)/apps/$(1)/%,$(AO)) $(WDEPS) $(WB)/native.o
	@mkdir -p $$(@D)
	$$(LD) -m elf_x86_64 -s -nostdlib --gc-sections -T user/user.ld -o $$@ $$(filter %.o,$$^) --start-group $$(filter %.a,$$^) --end-group
endef
$(foreach a,$(APPS),$(eval $(call app-rule,$(a))))
.PHONY: desktop-objects native-desktop
desktop-objects: $(WO) $(TO) $(AO) $(WB)/native.o
DESKTOP_BINS := $(addprefix $(WB)/bin/,$(APPS) xterm)
native-desktop: $(DESKTOP_BINS) $(BUILD)/elf-test
	@set -e; for a in $(DESKTOP_BINS); do $(BUILD)/elf-test $$a; done
