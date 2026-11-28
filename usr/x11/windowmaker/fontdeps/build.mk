ifdef X11_SERVER
WM_FONT_DIR := $(WM_DIR)/fontdeps
WM_FONT_VENDOR := $(WM_FONT_DIR)/vendor
WM_EXPAT := $(WM_FONT_VENDOR)/expat-2.11.0/lib
WM_RENDER := $(WM_FONT_VENDOR)/libXrender-0.9.12
WM_EXPAT_NAMES := xmlparse xmlrole xmltok xcs random_getentropy
WM_EXPAT_OBJS := $(addprefix $(WM_BUILD)/expat/,$(addsuffix .o,$(WM_EXPAT_NAMES)))
WM_RENDER_OBJS := $(patsubst $(WM_RENDER)/src/%.c,$(WM_BUILD)/xrender/%.o,$(wildcard $(WM_RENDER)/src/*.c))
.PHONY: windowmaker-expat windowmaker-xrender
windowmaker-expat: $(WM_BUILD)/libexpat.a
windowmaker-xrender: $(WM_BUILD)/libXrender.a
$(WM_EXPAT_OBJS): $(WM_BUILD)/expat/%.o: $(WM_EXPAT)/%.c $(WM_FONT_DIR)/config/expat_config.h $(SDK)/include/.ready $(WM_FONT_DIR)/build.mk
	$(Q)mkdir -p $(@D)
	$(call quiet,CC,$@)
	$(Q)$(CC) $(SDK_CFLAGS) -g0 -O2 -std=gnu99 -I$(WM_FONT_DIR)/config -I$(WM_EXPAT) -c -o $@ $<
$(WM_BUILD)/libexpat.a: $(WM_EXPAT_OBJS)
	$(call quiet,AR,$@)
	$(Q)rm -f $@
	$(Q)$(AR) rcs $@ $^
$(WM_RENDER_OBJS): $(WM_BUILD)/xrender/%.o: $(WM_RENDER)/src/%.c $(SDK)/include/.ready $(FVWM_BUILD)/include/config.h $(FVWM_BUILD)/include/X11/Xpoll.h $(WM_FONT_DIR)/config/xrender-compat.h $(WM_FONT_DIR)/build.mk
	$(Q)mkdir -p $(@D)
	$(call quiet,CC,$@)
	$(Q)$(CC) $(SDK_CFLAGS) -g0 -O2 -std=gnu99 -DHAVE_CONFIG_H -include $(WM_FONT_DIR)/config/xrender-compat.h -I$(FVWM_BUILD)/include -I$(FVWM)/include -I$(FVWM_XLIB)/include -I$(FVWM_PROTO) -I$(WM_RENDER)/include/X11/extensions -c -o $@ $<
$(WM_BUILD)/libXrender.a: $(WM_RENDER_OBJS)
	$(call quiet,AR,$@)
	$(Q)rm -f $@
	$(Q)$(AR) rcs $@ $^
.PHONY: windowmaker-fontdeps-test check-windowmaker-expat
windowmaker-fontdeps-test: $(WM_BUILD)/expat-test $(WM_BUILD)/xrender-test
$(WM_BUILD)/expat-test.o: $(WM_FONT_DIR)/expat-test.c $(SDK)/include/.ready
	$(Q)mkdir -p $(@D)
	$(Q)$(CC) $(SDK_CFLAGS) -I$(WM_EXPAT) -c -o $@ $<
$(WM_BUILD)/expat-test: $(WM_BUILD)/expat-test.o $(WM_BUILD)/libexpat.a $(SDK)/crt0.o $(SDK)/user.ld $(SDK)/libc.a $(SDK)/libm.a
	$(call quiet,LD,$@)
	$(Q)$(SMALL_LINK) -s --gc-sections -T $(SDK)/user.ld -o $@ $(filter %.o,$^) --start-group $(filter %.a,$^) --end-group
$(WM_BUILD)/xrender-test.o: $(WM_FONT_DIR)/xrender-test.c $(SDK)/include/.ready
	$(Q)mkdir -p $(@D)
	$(Q)$(CC) $(SDK_CFLAGS) -I$(WM_RENDER)/include -I$(FVWM_PROTO) -c -o $@ $<
$(WM_BUILD)/xrender-test: $(WM_BUILD)/xrender-test.o $(WM_BUILD)/libXrender.a $(SDK)/crt0.o $(SDK)/user.ld $(SDK)/libX11.a $(SDK)/libc.a
	$(call quiet,LD,$@)
	$(Q)$(SMALL_LINK) -s --gc-sections -T $(SDK)/user.ld -o $@ $(filter %.o,$^) --start-group $(filter %.a,$^) --end-group
check-windowmaker-expat:
	$(Q)mkdir -p $(WM_BUILD)
	$(Q)$(HOSTCC) -O2 -I$(WM_FONT_DIR)/config -I$(WM_EXPAT) $(addprefix $(WM_EXPAT)/,$(addsuffix .c,$(WM_EXPAT_NAMES))) $(WM_FONT_DIR)/expat-test.c -o $(WM_BUILD)/expat-host-test
	$(Q)$(WM_BUILD)/expat-host-test
WM_XFT := $(WM_FONT_VENDOR)/libXft-2.3.9
WM_FC := $(WM_FONT_VENDOR)/fontconfig-2.15.0
WM_XFT_OBJS := $(patsubst $(WM_XFT)/src/%.c,$(WM_BUILD)/xft/%.o,$(wildcard $(WM_XFT)/src/*.c))
.PHONY: windowmaker-xft
windowmaker-xft: $(WM_BUILD)/libXft.a
$(WM_XFT_OBJS): $(WM_BUILD)/xft/%.o: $(WM_XFT)/src/%.c $(SDK)/include/.ready $(FVWM_BUILD)/include/config.h $(FVWM_BUILD)/include/X11/Xpoll.h $(WM_FONT_DIR)/build.mk
	$(Q)mkdir -p $(@D)
	$(call quiet,CC,$@)
	$(Q)$(CC) $(SDK_CFLAGS) -g0 -O2 -std=gnu99 -DHAVE_CONFIG_H -I$(FVWM_BUILD)/include -I$(FVWM)/include -I$(FVWM_XLIB)/include -I$(FVWM_PROTO) -I$(WM_RENDER)/include -I$(WM_XFT)/include -I$(WM_XFT)/include/X11/Xft -I$(WM_FC) -I$(FT_DIR)/include -c -o $@ $<
$(WM_BUILD)/libXft.a: $(WM_XFT_OBJS)
	$(call quiet,AR,$@)
	$(Q)rm -f $@
	$(Q)$(AR) rcs $@ $^
endif

ifdef X11_SERVER
WM_FC_CONFIG := $(WM_FONT_DIR)/config/fc
WM_FC_NAMES := fcatomic fccache fccfg fccharset fccompat fcdbg fcdefault fcdir fcformat fcfreetype fcfs fcptrlist fchash fcinit fclang fclist fcmatch fcmatrix fcmutex fcname fcobjs fcpat fcrange fcserialize fcstat fcstr fcweight fcxml ftglue
WM_FC_NAMES := $(filter-out fcmutex,$(WM_FC_NAMES))
WM_FC_OBJS := $(addprefix $(WM_BUILD)/fc/,$(addsuffix .o,$(WM_FC_NAMES)))
.PHONY: windowmaker-fontconfig
windowmaker-fontconfig: $(WM_BUILD)/libfontconfig.a
$(WM_FC_OBJS): $(WM_BUILD)/fc/%.o: $(WM_FC)/src/%.c $(SDK)/include/.ready $(wildcard $(WM_FC_CONFIG)/*.h) $(WM_FONT_DIR)/build.mk
	$(Q)mkdir -p $(@D)
	$(call quiet,CC,$@)
	$(Q)$(CC) $(SDK_CFLAGS) -g0 -O2 -std=gnu99 -DHAVE_CONFIG_H -D__project9__ -I$(WM_FC_CONFIG) -I$(WM_FC) -I$(WM_FC)/src -I$(WM_EXPAT) -I$(FT_DIR)/include -c -o $@ $<
$(WM_BUILD)/libfontconfig.a: $(WM_FC_OBJS)
	$(call quiet,AR,$@)
	$(Q)rm -f $@
	$(Q)$(AR) rcs $@ $^
endif
