# Project9 contributions are under ISC. See LICENSE for scope and upstream terms.

ifdef X11_SERVER
XORG_APPS_DIR := usr/x11/apps
XORG_APPS_VENDOR := $(XORG_APPS_DIR)/vendor
XORG_APPS_BUILD := $(BUILD)/x11-upstream
XORG_APP_NAMES := $(notdir $(X11_UPSTREAM))
XORG_APP_DEPS := $(XTERM_BUILD)/native.o $(SDK)/crt0.o $(SDK)/user.ld $(XTERM_BUILD)/libwidgets.a $(SDK)/libX11.a $(SDK)/libc.a $(SDK)/libm.a
XORG_APP_FLAGS := -I$(XORG_APPS_DIR)/include -DMAXHOSTNAMELEN=64 -DOLDXAW
$(XORG_APPS_BUILD)/xrdb/xrdb.o: XORG_APP_FLAGS += -DHAS_MKSTEMP
$(XORG_APPS_BUILD)/xinit/xinit.o: XORG_APP_FLAGS += -D_POSIX_SOURCE -DRETSIGTYPE=void -DBINDIR='"/usr/X11/bin"'
XORG_APP_SRC := $(foreach app,$(XORG_APP_NAMES),$(wildcard $(XORG_APPS_VENDOR)/$(app)/*.c))
XORG_NATIVE_NAMES := xlogo xmessage xev xcalc xmem
XORG_NATIVE_OBJS := $(foreach app,$(XORG_NATIVE_NAMES),$(XORG_APPS_BUILD)/$(app)/$(app).o)
XORG_APP_OBJS := $(patsubst $(XORG_APPS_VENDOR)/%.c,$(XORG_APPS_BUILD)/%.o,$(XORG_APP_SRC))


$(XORG_APPS_BUILD)/xcalc/xcalc.o: $(XORG_APPS_DIR)/native/xcalc/calc.h

$(XORG_NATIVE_OBJS): $(XORG_APPS_BUILD)/%.o: $(XORG_APPS_DIR)/native/%.c $(XORG_APPS_DIR)/native/common.h $(SDK)/include/.ready $(FVWM_BUILD)/include/X11/Xpoll.h $(XORG_APPS_DIR)/build.mk
	$(Q)mkdir -p $(@D)
	$(call quiet,CC,$@)
	$(Q)$(CC) $(XTERM_CFLAGS) $(XORG_APP_FLAGS) -I$(XORG_APPS_DIR)/native -c -o $@ $<

$(XORG_APP_OBJS): $(XORG_APPS_BUILD)/%.o: $(XORG_APPS_VENDOR)/%.c $(SDK)/include/.ready $(FVWM_BUILD)/include/X11/Xpoll.h $(XORG_APPS_DIR)/build.mk
	$(Q)mkdir -p $(@D)
	$(call quiet,CC,$@)
	$(Q)$(CC) $(XTERM_CFLAGS) $(XORG_APP_FLAGS) -I$(dir $<) -c -o $@ $<

define xorg-app
$(XORG_APPS_BUILD)/bin/$(1): $(filter $(XORG_APPS_BUILD)/$(1)/%,$(XORG_APP_OBJS) $(XORG_NATIVE_OBJS)) $(XORG_APP_DEPS)
	$$(Q)mkdir -p $$(@D)
	$$(call quiet,LD,$$@)
	$$(Q)$$(SMALL_LINK) -s --gc-sections -T $$(SDK)/user.ld -o $$@ $$(filter %.o,$$^) 	  --start-group $$(filter %.a,$$^) --end-group
endef

$(foreach app,$(XORG_APP_NAMES),$(eval $(call xorg-app,$(app))))


$(XORG_APPS_BUILD)/xrdb-temp.o: $(XORG_APPS_DIR)/compat/xrdb-temp.c $(SDK)/include/.ready
	$(Q)mkdir -p $(@D)
	$(call quiet,CC,$@)
	$(Q)$(CC) $(SDK_CFLAGS) -c -o $@ $<


endif

ifdef X11_SERVER
$(X11_STARTX): $(XORG_APPS_VENDOR)/xinit/startx.cpp $(XORG_APPS_DIR)/build.mk
	$(Q)mkdir -p $(@D)
	$(call quiet,GEN,$@)
	$(Q)$(CC) -E -P -x c -undef -DPROJECT9 -DSHELL_CMD=/bin/sh $< 	  | sed 's/^XCOMM */#/; s|^#! */|#!/|' > $@.tmp
	$(Q)chmod 755 $@.tmp
	$(Q)mv $@.tmp $@
endif

ifdef X11_SERVER
.PHONY: check-xsession
check-xsession: $(X11_STARTX)
	$(Q)$(PYTHON) tools/xsession-test.py
endif

ifdef X11_SERVER
XAPPLICATIONS_BINS := $(X11_APPS) $(filter-out %/xinit,$(X11_UPSTREAM)) $(XTERM_PROGRAM)
.PHONY: xapplications-package
xapplications-package: $(XAPPLICATIONS_BINS) $(BUILD)/x11/NOTICES
	$(Q)git diff HEAD --quiet && test -z "$$(git ls-files --others --exclude-standard)" || { echo 'commit all source changes before packaging xapplications' >&2; exit 1; }
	$(Q)set -e; \
	  mkdir -p '$(BUILD)/packages'; \
	  tmp=$$(mktemp -d '$(BUILD)/.xapps-package.XXXXXX'); \
	  trap 'rm -rf "$$tmp"' 0; \
	  local="$$tmp/root/usr/local"; \
	  mkdir -p "$$local/bin" "$$local/share/doc/xapplications"; \
	  cp $(XAPPLICATIONS_BINS) "$$local/bin/"; \
	  chmod 755 "$$local/bin/"*; \
	  cp LICENSE '$(BUILD)/x11/NOTICES' "$$local/share/doc/xapplications/"; \
	  revision=$$(git rev-parse HEAD); \
	  printf 'source: https://github.com/ja1ldy/project9/tree/%s\nbuild: make ARCH=i386 PKSH=legacy xapplications-package\n' "$$revision" > "$$local/share/doc/xapplications/SOURCE"; \
	  $(PYTHON) tools/mkpkg.py "$$tmp/root" xapplications 1.1 "$$tmp/xapplications-1.1-i386.tar.gz"; \
	  mv "$$tmp/xapplications-1.1-i386.tar.gz" '$(BUILD)/packages/'
endif

ifdef X11_SERVER
XBASE_INIT := $(BUILD)/xbase/xinit
$(BUILD)/xbase/xinit.o: $(XORG_APPS_VENDOR)/xinit/xinit.c $(SDK)/include/.ready $(FVWM_BUILD)/include/X11/Xpoll.h $(XORG_APPS_DIR)/build.mk
	$(Q)mkdir -p $(@D)
	$(call quiet,CC,$@)
	$(Q)$(CC) $(XTERM_CFLAGS) $(XORG_APP_FLAGS) -D_POSIX_SOURCE -DRETSIGTYPE=void \
	  -DBINDIR='"/usr/local/bin"' -DSYSTEM_XINITRC='"/usr/local/share/X11/xinit/xinitrc"' \
	  -DSYSTEM_XSERVERRC='"/usr/local/share/X11/xinit/xserverrc"' \
	  -DSYSTEM_FVWMRC='"/usr/local/share/fvwm/fvwmrc"' -c -o $@ $<

$(XBASE_INIT): $(BUILD)/xbase/xinit.o $(XORG_APP_DEPS)
	$(call quiet,LD,$@)
	$(Q)$(SMALL_LINK) -s --gc-sections -T $(SDK)/user.ld -o $@ $(filter %.o,$^) \
	  --start-group $(filter %.a,$^) --end-group

.PHONY: tinyx-package xbase-package fvwm-package desktop-packages check-desktop-packages check-desktop-archives
tinyx-package: $(X11_SERVER) $(BUILD)/x11/NOTICES
	$(Q)$(PYTHON) tools/desktop-package.py tinyx $(BUILD)
xbase-package: $(XBASE_INIT) $(BUILD)/x11/NOTICES
	$(Q)$(PYTHON) tools/desktop-package.py xbase $(BUILD)
fvwm-package: $(FVWM_PROGRAM) $(BUILD)/x11/NOTICES
	$(Q)$(PYTHON) tools/desktop-package.py fvwm $(BUILD)
desktop-packages: tinyx-package xbase-package fvwm-package xapplications-package
check-desktop-packages:
	$(Q)$(PYTHON) tools/desktop-package-test.py
check-desktop-archives: desktop-packages check-pkg check-pkg-plan
	$(Q)$(PYTHON) tools/desktop-archive-test.py $(BUILD)
endif
