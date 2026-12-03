ifdef X11_SERVER
WM_DIR := usr/x11/windowmaker
WM_SOURCE := $(WM_DIR)/vendor/WindowMaker-0.96.0
WM_RASTER := $(WM_SOURCE)/wrlib
WM_BUILD := $(BUILD)/windowmaker
WM_RASTER_NAMES := raster alpha_combine draw color load save gradient xpixmap convert context misc scale rotate flip convolve save_xpm xutil load_ppm load_xpm_normalized load_png save_png load_jpeg save_jpeg
WM_RASTER_OBJS := $(addprefix $(WM_BUILD)/wrlib/,$(addsuffix .o,$(WM_RASTER_NAMES)))
WM_CFLAGS = $(SDK_CFLAGS) -D__project9__ -g0 -O2 -std=gnu99 -include strings.h -I$(WM_BUILD)/include -I$(WM_RASTER) -I$(FVWM_XLIB)/include -I$(FVWM_PROTO)

.PHONY: windowmaker-wraster
windowmaker-wraster: $(WM_BUILD)/libwraster.a

$(WM_BUILD)/include/config.h: $(WM_DIR)/wraster-config.h
	$(Q)mkdir -p $(@D)
	$(Q)cp $< $@

$(WM_BUILD)/include/wraster.h: $(WM_RASTER)/wraster.h.in
	$(Q)mkdir -p $(@D)
	$(Q)sed '/^@USE_XSHM@/d' $< > $@.tmp
	$(Q)mv $@.tmp $@

$(WM_RASTER_OBJS): $(WM_BUILD)/wrlib/%.o: $(WM_RASTER)/%.c $(WM_BUILD)/include/config.h $(WM_BUILD)/include/wraster.h $(SDK)/include/.ready $(SDK)/include/png.h $(SDK)/include/pngconf.h $(SDK)/include/pnglibconf.h $(SDK)/include/jpeglib.h $(SDK)/include/jconfig.h $(SDK)/include/jmorecfg.h $(WM_DIR)/build.mk
	$(Q)mkdir -p $(@D)
	$(call quiet,CC,$@)
	$(Q)$(CC) $(WM_CFLAGS) -c -o $@ $<

$(WM_BUILD)/libwraster.a: $(WM_RASTER_OBJS)
	$(call quiet,AR,$@)
	$(Q)rm -f $@
	$(Q)$(AR) rcs $@ $^

endif

ifdef X11_SERVER
.PHONY: windowmaker-wraster-test
windowmaker-wraster-test: $(WM_BUILD)/wraster-test

$(WM_BUILD)/wraster-test.o: $(WM_DIR)/wraster-test.c $(WM_BUILD)/include/wraster.h $(SDK)/include/.ready
	$(Q)mkdir -p $(@D)
	$(call quiet,CC,$@)
	$(Q)$(CC) $(WM_CFLAGS) -c -o $@ $<

$(WM_BUILD)/wraster-test: $(WM_BUILD)/wraster-test.o $(WM_BUILD)/libwraster.a $(SDK)/crt0.o $(SDK)/user.ld $(SDK)/libX11.a $(SDK)/libpng.a $(SDK)/libjpeg.a $(SDK)/libz.a $(SDK)/libm.a $(SDK)/libc.a
	$(call quiet,LD,$@)
	$(Q)$(SMALL_LINK) -s --gc-sections -T $(SDK)/user.ld -o $@ $(filter %.o,$^) --start-group $(filter %.a,$^) --end-group
endif

ifdef X11_SERVER
WM_CLIENT_NAMES := app command event menu
WM_CLIENT_OBJS := $(addprefix $(WM_BUILD)/wmlib/,$(addsuffix .o,$(WM_CLIENT_NAMES)))

.PHONY: windowmaker-wmlib windowmaker-wmlib-test
windowmaker-wmlib: $(WM_BUILD)/libWMaker.a
windowmaker-wmlib-test: $(WM_BUILD)/wmlib-test

$(WM_CLIENT_OBJS): $(WM_BUILD)/wmlib/%.o: $(WM_SOURCE)/wmlib/%.c $(wildcard $(WM_SOURCE)/wmlib/*.h) $(SDK)/include/.ready $(WM_DIR)/build.mk
	$(Q)mkdir -p $(@D)
	$(call quiet,CC,$@)
	$(Q)$(CC) $(WM_CFLAGS) -c -o $@ $<

$(WM_BUILD)/libWMaker.a: $(WM_CLIENT_OBJS)
	$(call quiet,AR,$@)
	$(Q)rm -f $@
	$(Q)$(AR) rcs $@ $^

$(WM_BUILD)/wmlib-test.o: $(WM_DIR)/wmlib-test.c $(WM_SOURCE)/wmlib/WMaker.h $(SDK)/include/.ready $(WM_DIR)/build.mk
	$(Q)mkdir -p $(@D)
	$(call quiet,CC,$@)
	$(Q)$(CC) $(WM_CFLAGS) -I$(WM_SOURCE)/wmlib -c -o $@ $<

$(WM_BUILD)/wmlib-test: $(WM_BUILD)/wmlib-test.o $(WM_BUILD)/libWMaker.a $(SDK)/crt0.o $(SDK)/user.ld $(SDK)/libX11.a $(SDK)/libc.a
	$(call quiet,LD,$@)
	$(Q)$(SMALL_LINK) -s --gc-sections -T $(SDK)/user.ld -o $@ $(filter %.o,$^) --start-group $(filter %.a,$^) --end-group
endif

include usr/x11/windowmaker/fontdeps/build.mk

ifdef X11_SERVER
WM_WINGS := $(WM_SOURCE)/WINGs
WM_APP := $(WM_SOURCE)/src
WM_PREF := $(WM_SOURCE)/WPrefs.app
WM_WINGS_NAMES := configuration dragcommon dragdestination dragsource selection wappresource wballoon wbox wbrowser wbutton wcolor wcolorpanel wcolorwell wevent wfilepanel wframe wfont wfontpanel widgets winputmethod wlabel wlist wmenuitem wmisc wpanel wpixmap wpopupbutton wprogressindicator wruler wscroller wscrollview wslider wsplitview wtabview wtext wtextfield wview wwindow
WM_UTIL_NAMES := array bagtree data error findfile handlers hashtable memory menuparser menuparser_macros misc notification proplist string tree userdefaults usleep wapplication wutil
WM_APP_NAMES := actions appicon application appmenu balloon client colormap cycling defaults dialog dock dockedapp event framewin geomview icon main menu monitor moveres pixmap placement properties resources rootmenu screen session shutdown switchpanel stacking startup superfluous switchmenu texture usermenu xinerama xutil wcore wdefaults window winmenu winspector wmspec workspace wsmap xdnd motif osdep_stub misc xmodifier
WM_PREF_NAMES := main WPrefs Appearance Configurations Docks Expert Focus FontSimple HotCornerShortcuts Icons KeyboardShortcuts Menu MenuPreferences MouseSettings Paths Preferences TexturePanel WindowHandling Workspace double editmenu xmodifier
WM_WINGS_OBJS := $(addprefix $(WM_BUILD)/wings/,$(addsuffix .o,$(WM_WINGS_NAMES) $(WM_UTIL_NAMES)))
WM_APP_OBJS := $(addprefix $(WM_BUILD)/app/,$(addsuffix .o,$(WM_APP_NAMES)))
WM_PREF_OBJS := $(addprefix $(WM_BUILD)/prefs/,$(addsuffix .o,$(WM_PREF_NAMES)))
WM_FULL_FLAGS = $(SDK_CFLAGS) -D__project9__ -g0 -O2 -std=gnu99 -include $(WM_DIR)/wmaker-config.h -include $(WM_DIR)/wmaker-compat.h -I$(WM_DIR)/compat -I$(WM_DIR) -I$(WM_BUILD)/include -I$(WM_BUILD)/include/WINGs -I$(WM_WINGS) -I$(WM_WINGS)/WINGs -I$(WM_APP) -I$(WM_RENDER)/include -I$(WM_XFT)/include -I$(WM_FC) -I$(FT_DIR)/include -I$(FVWM_XLIB)/include -I$(FVWM_PROTO)
WM_FULL_DEPS = $(SDK)/include/.ready $(WM_BUILD)/include/config.h $(WM_BUILD)/include/wraster.h $(WM_BUILD)/include/WINGs/WINGsP.h $(WM_DIR)/wmaker-config.h $(WM_DIR)/wmaker-compat.h $(WM_DIR)/build.mk
$(WM_BUILD)/include/WINGs/WINGsP.h: $(WM_WINGS)/WINGs/WINGsP.h.in
	$(Q)mkdir -p $(@D)
	$(Q)sed '/^@USE_PANGO@/d' $< > $@
$(WM_WINGS_OBJS): $(WM_BUILD)/wings/%.o: $(WM_WINGS)/%.c $(WM_FULL_DEPS)
	$(Q)mkdir -p $(@D)
	$(call quiet,CC,$@)
	$(Q)$(CC) $(WM_FULL_FLAGS) -DRESOURCE_PATH='"/usr/local/share/WINGs"' -c -o $@ $<
$(WM_APP_OBJS): $(WM_BUILD)/app/%.o: $(WM_APP)/%.c $(WM_FULL_DEPS)
	$(Q)mkdir -p $(@D)
	$(call quiet,CC,$@)
	$(Q)$(CC) $(WM_FULL_FLAGS) -c -o $@ $<
$(WM_PREF_OBJS): $(WM_BUILD)/prefs/%.o: $(WM_PREF)/%.c $(WM_FULL_DEPS)
	$(Q)mkdir -p $(@D)
	$(call quiet,CC,$@)
	$(Q)$(CC) $(WM_FULL_FLAGS) -DRESOURCE_PATH='"/usr/local/share/WPrefs"' -c -o $@ $<
$(WM_BUILD)/libWINGs.a: $(WM_WINGS_OBJS)
	$(call quiet,AR,$@)
	$(Q)rm -f $@
	$(Q)$(AR) rcs $@ $^
WM_FULL_LIBS = $(WM_BUILD)/libWINGs.a $(WM_BUILD)/libwraster.a $(WM_BUILD)/libfontconfig.a $(WM_BUILD)/libexpat.a $(WM_BUILD)/libXft.a $(WM_BUILD)/libXrender.a $(FT_LIBRARY) $(SDK)/libX11.a $(SDK)/libpng.a $(SDK)/libjpeg.a $(SDK)/libz.a $(SDK)/libm.a $(SDK)/libc.a
.PHONY: windowmaker windowmaker-wings
windowmaker-wings: $(WM_BUILD)/libWINGs.a
windowmaker: $(WM_BUILD)/wmaker $(WM_BUILD)/WPrefs
$(WM_BUILD)/wmaker: $(WM_APP_OBJS) $(SDK)/crt0.o $(SDK)/user.ld $(WM_FULL_LIBS) $(WM_BUILD)/wmaker-compat.o
	$(call quiet,LD,$@)
	$(Q)$(SMALL_LINK) -s --gc-sections -T $(SDK)/user.ld -o $@ $(filter %.o,$^) --start-group $(filter %.a,$^) --end-group
$(WM_BUILD)/WPrefs: $(WM_PREF_OBJS) $(SDK)/crt0.o $(SDK)/user.ld $(WM_FULL_LIBS) $(WM_BUILD)/wmaker-compat.o
	$(call quiet,LD,$@)
	$(Q)$(SMALL_LINK) -s --gc-sections -T $(SDK)/user.ld -o $@ $(filter %.o,$^) --start-group $(filter %.a,$^) --end-group
endif
ifdef X11_SERVER
$(WM_BUILD)/wmaker-compat.o: $(WM_DIR)/wmaker-compat.c $(WM_FULL_DEPS)
	$(Q)$(CC) $(WM_FULL_FLAGS) -c -o $@ $<
endif
ifdef X11_SERVER
WM_TOOLS := wmsetbg wdread wdwrite geticonset seticons wxcopy wxpaste wmagnify getstyle setstyle
WM_TOOL_BINS := $(addprefix $(WM_BUILD)/,$(WM_TOOLS))
WM_TOOL_OBJS := $(addsuffix .o,$(WM_TOOL_BINS))
$(WM_TOOL_OBJS): $(WM_BUILD)/%.o: $(WM_SOURCE)/util/%.c $(WM_FULL_DEPS)
	$(Q)mkdir -p $(@D)
	$(call quiet,CC,$@)
	$(Q)$(CC) $(WM_FULL_FLAGS) -c -o $@ $<
$(WM_TOOL_BINS): %: %.o $(SDK)/crt0.o $(SDK)/user.ld $(WM_FULL_LIBS) $(WM_BUILD)/wmaker-compat.o
	$(call quiet,LD,$@)
	$(Q)$(SMALL_LINK) -s --gc-sections -T $(SDK)/user.ld -o $@ $(filter %.o,$^) --start-group $(filter %.a,$^) --end-group
windowmaker: $(WM_TOOL_BINS)
endif
ifdef X11_SERVER
$(WM_BUILD)/fontconv.o: $(WM_SOURCE)/util/fontconv.c $(WM_FULL_DEPS)
	$(Q)$(CC) $(WM_FULL_FLAGS) -c -o $@ $<
$(WM_BUILD)/getstyle $(WM_BUILD)/setstyle: $(WM_BUILD)/fontconv.o
endif
ifdef X11_SERVER
$(WM_BUILD)/wmaker.inst.o: $(WM_DIR)/wmaker-inst.c $(WM_FULL_DEPS)
	$(Q)$(CC) $(WM_FULL_FLAGS) -c -o $@ $<
$(WM_BUILD)/wmaker.inst: $(WM_BUILD)/wmaker.inst.o $(SDK)/crt0.o $(SDK)/user.ld $(WM_FULL_LIBS) $(WM_BUILD)/wmaker-compat.o
	$(call quiet,LD,$@)
	$(Q)$(SMALL_LINK) -s --gc-sections -T $(SDK)/user.ld -o $@ $(filter %.o,$^) --start-group $(filter %.a,$^) --end-group
windowmaker: $(WM_BUILD)/wmaker.inst
endif

ifdef X11_SERVER
.PHONY: windowmaker-package
windowmaker-package: windowmaker
	$(Q)git diff HEAD --quiet || { echo 'commit tracked source changes before packaging windowmaker' >&2; exit 1; }
	$(Q)set -e; \
	  mkdir -p '$(BUILD)/packages'; \
	  tmp=$$(mktemp -d '$(BUILD)/.wm-package.XXXXXX'); \
	  trap 'rm -rf "$$tmp"' 0; \
	  $(PYTHON) $(WM_DIR)/stage.py "$$tmp/root" '$(WM_BUILD)'; \
	  revision=$$(git rev-parse HEAD); \
	  printf 'source: https://github.com/ja1ldy/project9/tree/%s\nbuild: make ARCH=i386 PKSH=legacy windowmaker-package\n' "$$revision" > "$$tmp/root/usr/local/share/doc/windowmaker/SOURCE"; \
	  $(PYTHON) tools/mkpkg.py "$$tmp/root" windowmaker 0.96.0 "$$tmp/windowmaker-0.96.0-i386.tar.gz"; \
	  mv "$$tmp/windowmaker-0.96.0-i386.tar.gz" '$(BUILD)/packages/'
endif
