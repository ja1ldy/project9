# Project9 contributions are under ISC. See LICENSE for scope and upstream terms.
ifneq ($(X11_SERVER),)
NSFB := usr/netsurf/libnsfb
NSFB_SOURCES := $(addprefix $(NSFB)/src/,libnsfb.c dump.c cursor.c palette.c \
  plot/api.c plot/util.c plot/generic.c plot/32bpp-xrgb8888.c plot/32bpp-xbgr8888.c \
  plot/16bpp.c plot/8bpp.c surface/surface.c surface/ram.c surface/xlib.c)
NSFB_OBJECTS := $(patsubst $(NSFB)/src/%.c,$(BUILD)/netsurf/%.o,$(NSFB_SOURCES))
NSFB_HEADERS := $(wildcard $(NSFB)/include/*.h)
NSFB_FLAGS := -I$(NSFB)/include -I$(NSFB)/src
SDK_FILES += $(SDK)/libnsfb.a $(SDK)/libnsfb-LICENSE.txt $(patsubst $(NSFB)/include/%,$(SDK)/include/%,$(NSFB_HEADERS))
$(BUILD)/netsurf/%.o: $(NSFB)/src/%.c $(NSFB_HEADERS) $(shell find $(NSFB)/src -type f) $(SDK)/include/.ready $(X11_SDK_HEADERS)
	$(Q)mkdir -p $(@D)
	$(call quiet,CC,$@)
	$(Q)$(CC) $(SDK_CFLAGS) $(NSFB_FLAGS) -D__project9__ -O2 -g0 -c -o $@ $<
$(SDK)/libnsfb.a: $(NSFB_OBJECTS)
	$(call quiet,AR,$@)
	$(Q)rm -f $@
	$(Q)$(AR) rcs $@ $^
$(SDK)/libnsfb-LICENSE.txt: $(NSFB)/COPYING
	$(Q)mkdir -p $(@D)
	$(Q)cp $< $@
$(patsubst $(NSFB)/include/%,$(SDK)/include/%,$(NSFB_HEADERS)): $(SDK)/include/%: $(NSFB)/include/%
	$(Q)mkdir -p $(@D)
	$(Q)cp $< $@
$(BUILD)/netsurf/nsfbtest.o: usr/bin/nsfbtest.c $(NSFB_HEADERS) $(SDK)/include/.ready
	$(Q)mkdir -p $(@D)
	$(Q)$(CC) $(SDK_CFLAGS) $(NSFB_FLAGS) -O2 -c -o $@ $<
$(BUILD)/bin/nsfbtest: $(BUILD)/netsurf/nsfbtest.o $(SDK)/crt0.o $(SDK)/libnsfb.a $(SDK)/libX11.a $(SDK)/libm.a $(SDK)/libc.a $(SDK)/user.ld
	$(Q)mkdir -p $(@D)
	$(call quiet,LD,$@)
	$(Q)$(SMALL_LINK) -s --gc-sections -T $(SDK)/user.ld -o $@ $(SDK)/crt0.o $< $(SDK)/libnsfb.a $(SDK)/libX11.a $(SDK)/libm.a $(SDK)/libc.a
.PHONY: check-nsfb-xlib
check-nsfb-xlib:
	$(Q)mkdir -p $(BUILD)
	$(Q)$(HOSTCC) -O2 -ffunction-sections -fdata-sections $(NSFB_FLAGS) -Iusr/netsurf/browser -Iusr/netsurf/browser/include -Iusr/netsurf/browser/frontends tools/nsfb-xlib-test.c $(NSFB_SOURCES) usr/netsurf/browser/frontends/framebuffer/fbtk/event.c -Wl,--gc-sections -lX11 -o $(BUILD)/nsfb-xlib-test
	$(Q)xvfb-run -a $(BUILD)/nsfb-xlib-test
endif
