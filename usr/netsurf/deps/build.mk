# Project9 contributions are under ISC. See LICENSE for scope and upstream terms.
BDEPS := usr/netsurf/deps
ZLIB := $(BDEPS)/zlib
PNG := $(BDEPS)/libpng
ZOBJ := $(patsubst $(ZLIB)/%.c,$(BUILD)/browser/zlib/%.o,$(wildcard $(ZLIB)/*.c))
POBJ := $(patsubst $(PNG)/%.c,$(BUILD)/browser/libpng/%.o,$(filter-out %/pngtest.c,$(wildcard $(PNG)/*.c)))
BHEADERS := $(addprefix $(SDK)/include/,zlib.h zconf.h png.h pngconf.h pnglibconf.h)
SDK_FILES += $(SDK)/libz.a $(SDK)/libpng.a $(BHEADERS) $(SDK)/zlib-LICENSE.txt $(SDK)/libpng-LICENSE.txt
$(BUILD)/browser/zlib/%.o: $(ZLIB)/%.c $(wildcard $(ZLIB)/*.h) $(SDK)/include/.ready
	$(Q)mkdir -p $(@D)
	$(call quiet,CC,$@)
	$(Q)$(CC) $(SDK_CFLAGS) -O2 -g0 -DHAVE_UNISTD_H=1 -c -o $@ $<
$(BUILD)/browser/libpng/%.o: $(PNG)/%.c $(wildcard $(PNG)/*.h) $(BHEADERS) $(SDK)/include/.ready
	$(Q)mkdir -p $(@D)
	$(call quiet,CC,$@)
	$(Q)$(CC) $(SDK_CFLAGS) -O2 -g0 -c -o $@ $<
$(SDK)/libz.a: $(ZOBJ)
	$(Q)rm -f $@
	$(Q)$(AR) rcs $@ $^
$(SDK)/libpng.a: $(POBJ)
	$(Q)rm -f $@
	$(Q)$(AR) rcs $@ $^
$(SDK)/include/zlib.h $(SDK)/include/zconf.h: $(SDK)/include/%: $(ZLIB)/% $(SDK)/include/.ready
	$(Q)cp $< $@
$(SDK)/include/png.h $(SDK)/include/pngconf.h $(SDK)/include/pnglibconf.h: $(SDK)/include/%: $(PNG)/% $(SDK)/include/.ready
	$(Q)cp $< $@
$(SDK)/zlib-LICENSE.txt: $(ZLIB)/LICENSE
	$(Q)mkdir -p $(@D)
	$(Q)cp $< $@
$(SDK)/libpng-LICENSE.txt: $(PNG)/LICENSE
	$(Q)mkdir -p $(@D)
	$(Q)cp $< $@
$(BUILD)/browser/imgtest.o: usr/bin/imgtest.c $(BHEADERS) $(SDK)/include/.ready
	$(Q)mkdir -p $(@D)
	$(Q)$(CC) $(SDK_CFLAGS) -O2 -c -o $@ $<
$(BUILD)/bin/imgtest: $(BUILD)/browser/imgtest.o $(SDK)/crt0.o $(SDK)/libpng.a $(SDK)/libz.a $(SDK)/libm.a $(SDK)/libc.a $(SDK)/user.ld
	$(Q)mkdir -p $(@D)
	$(call quiet,LD,$@)
	$(Q)$(SMALL_LINK) -s --gc-sections -T $(SDK)/user.ld -o $@ $(SDK)/crt0.o $< $(SDK)/libpng.a $(SDK)/libz.a $(SDK)/libm.a $(SDK)/libc.a
.PHONY: check-browser-images
check-browser-images:
	$(Q)mkdir -p $(BUILD)
	$(Q)$(HOSTCC) -O2 -DHAVE_UNISTD_H=1 -I$(ZLIB) -I$(PNG) usr/bin/imgtest.c $(wildcard $(ZLIB)/*.c) $(filter-out %/pngtest.c,$(wildcard $(PNG)/*.c)) -lm -o $(BUILD)/imgtest-host
	$(Q)$(BUILD)/imgtest-host
JPEG := $(BDEPS)/jpeg
include $(JPEG)/sources.mk
JOBJ := $(addprefix $(BUILD)/browser/jpeg/,$(JPEG_SRCS:.c=.o))
JHEADERS := $(addprefix $(SDK)/include/,jpeglib.h jconfig.h jmorecfg.h jerror.h)
SDK_FILES += $(SDK)/libjpeg.a $(JHEADERS) $(SDK)/libjpeg-LICENSE.txt $(SDK)/libjpeg-ijg-LICENSE.txt
$(BUILD)/browser/jpeg/%.o: $(JPEG)/src/%.c $(wildcard $(JPEG)/src/*.h) $(wildcard $(JPEG)/src/*.c) $(SDK)/include/.ready
	$(Q)mkdir -p $(@D)
	$(call quiet,CC,$@)
	$(Q)$(CC) $(SDK_CFLAGS) -I$(JPEG)/src -O2 -g0 -c -o $@ $<
$(SDK)/libjpeg.a: $(JOBJ)
	$(Q)rm -f $@
	$(Q)$(AR) rcs $@ $^
$(JHEADERS): $(SDK)/include/%: $(JPEG)/src/% $(SDK)/include/.ready
	$(Q)cp $< $@
$(SDK)/libjpeg-LICENSE.txt: $(JPEG)/LICENSE.md
	$(Q)cp $< $@
$(SDK)/libjpeg-ijg-LICENSE.txt: $(JPEG)/README.ijg
	$(Q)cp $< $@
$(BUILD)/browser/jpegtest.o: usr/bin/jpegtest.c $(JHEADERS) $(SDK)/include/.ready
	$(Q)mkdir -p $(@D)
	$(Q)$(CC) $(SDK_CFLAGS) -O2 -c -o $@ $<
$(BUILD)/bin/jpegtest: $(BUILD)/browser/jpegtest.o $(SDK)/crt0.o $(SDK)/libjpeg.a $(SDK)/libm.a $(SDK)/libc.a $(SDK)/user.ld
	$(Q)mkdir -p $(@D)
	$(call quiet,LD,$@)
	$(Q)$(SMALL_LINK) -s --gc-sections -T $(SDK)/user.ld -o $@ $(SDK)/crt0.o $< $(SDK)/libjpeg.a $(SDK)/libm.a $(SDK)/libc.a
WEBP := $(BDEPS)/webp
include $(WEBP)/sources.mk
WOBJ := $(addprefix $(BUILD)/browser/webp/,$(WEBP_SRCS:.c=.o))
WHEADERS := $(addprefix $(SDK)/include/webp/,decode.h encode.h demux.h types.h mux_types.h)
SDK_FILES += $(SDK)/libwebp.a $(WHEADERS) $(SDK)/libwebp-LICENSE.txt $(SDK)/libwebp-PATENTS.txt
$(BUILD)/browser/webp/%.o: $(WEBP)/%.c $(shell find $(WEBP) -name '*.h') $(SDK)/include/.ready
	$(Q)mkdir -p $(@D)
	$(call quiet,CC,$@)
	$(Q)$(CC) $(SDK_CFLAGS) -I$(WEBP) -I$(WEBP)/src -O2 -g0 -DHAVE_CONFIG_H -DP9_WEBP_SCALAR -c -o $@ $<
$(SDK)/libwebp.a: $(WOBJ)
	$(Q)rm -f $@
	$(Q)$(AR) rcs $@ $^
$(WHEADERS): $(SDK)/include/webp/%: $(WEBP)/src/webp/% $(SDK)/include/.ready
	$(Q)mkdir -p $(@D)
	$(Q)cp $< $@
$(SDK)/libwebp-LICENSE.txt: $(WEBP)/COPYING
	$(Q)cp $< $@
$(SDK)/libwebp-PATENTS.txt: $(WEBP)/PATENTS
	$(Q)cp $< $@
$(BUILD)/browser/webptest.o: usr/bin/webptest.c $(WHEADERS) $(SDK)/include/.ready
	$(Q)mkdir -p $(@D)
	$(Q)$(CC) $(SDK_CFLAGS) -O2 -c -o $@ $<
$(BUILD)/bin/webptest: $(BUILD)/browser/webptest.o $(SDK)/crt0.o $(SDK)/libwebp.a $(SDK)/libm.a $(SDK)/libc.a $(SDK)/user.ld
	$(Q)mkdir -p $(@D)
	$(call quiet,LD,$@)
	$(Q)$(SMALL_LINK) -s --gc-sections -T $(SDK)/user.ld -o $@ $(SDK)/crt0.o $< $(SDK)/libwebp.a $(SDK)/libm.a $(SDK)/libc.a
.PHONY: check-browser-libc check-browser-webp
check-browser-libc:
	$(Q)mkdir -p $(BUILD)
	$(Q)$(HOSTCC) -O2 -fno-builtin tools/browser-libc-test.c usr/libc/fp_decomp.c usr/libc/udivmod.c -lm -o $(BUILD)/browser-libc-test
	$(Q)$(BUILD)/browser-libc-test
check-browser-webp:
	$(Q)mkdir -p $(BUILD)
	$(Q)$(HOSTCC) -O2 -DHAVE_CONFIG_H -DP9_WEBP_SCALAR -I$(WEBP) -I$(WEBP)/src usr/bin/webptest.c $(addprefix $(WEBP)/,$(WEBP_SRCS)) -lm -o $(BUILD)/webptest-host
	$(Q)$(BUILD)/webptest-host
