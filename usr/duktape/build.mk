# Project9 contributions are under ISC. See LICENSE for scope and upstream terms.
DUKTAPE := usr/duktape
DUKTAPE_MATH := $(patsubst $(DUKTAPE)/libm/%.c,$(BUILD)/duktape/libm/%.o,$(wildcard $(DUKTAPE)/libm/*.c))
SDK_FILES += $(SDK)/libduktape.a $(SDK)/Duktape-LICENSE.txt $(SDK)/Duktape-math-LICENSE.txt $(BUILD)/duktape/headers.ready
$(SDK)/libm.a: $(DUKTAPE_MATH)
$(BUILD)/duktape/libm/%.o: $(DUKTAPE)/libm/%.c $(wildcard $(DUKTAPE)/libm/*.h) $(SDK)/include/.ready
	$(Q)mkdir -p $(@D)
	$(Q)$(CC) $(SDK_CFLAGS) -Os -g0 -fexcess-precision=standard -c -o $@ $<
$(BUILD)/duktape/duktape.o: $(DUKTAPE)/duktape.c $(DUKTAPE)/duktape.h $(DUKTAPE)/duk_config.h $(SDK)/include/.ready
	$(Q)mkdir -p $(@D)
	$(call quiet,CC,$@)
	$(Q)$(CC) $(SDK_CFLAGS) -Os -g0 -fexcess-precision=standard -ffloat-store -D__project9__ -c -o $@ $<
$(SDK)/libduktape.a: $(BUILD)/duktape/duktape.o
	$(call quiet,AR,$@)
	$(Q)rm -f $@
	$(Q)$(AR) rcs $@ $^
$(SDK)/Duktape-LICENSE.txt: $(DUKTAPE)/LICENSE.txt
	$(Q)mkdir -p $(@D)
	$(Q)cp $< $@
$(SDK)/Duktape-math-LICENSE.txt: $(DUKTAPE)/libm/LICENSE.txt
	$(Q)mkdir -p $(@D)
	$(Q)cp $< $@
$(BUILD)/duktape/headers.ready: $(DUKTAPE)/build.mk $(DUKTAPE)/duktape.h $(DUKTAPE)/duk_config.h $(SDK)/include/.ready
	$(Q)mkdir -p $(@D) $(SDK)/include
	$(Q)cp $(DUKTAPE)/duktape.h $(SDK)/include/
	$(Q){ printf '%s\n' '#ifndef __project9__' '#define __project9__ 1' '#endif'; cat $(DUKTAPE)/duk_config.h; } > $(SDK)/include/duk_config.h
	$(Q)touch $@
$(BUILD)/duktape/duktest.o: usr/bin/duktest.c $(BUILD)/duktape/headers.ready
	$(Q)$(CC) $(SDK_CFLAGS) -Os -D__project9__ -c -o $@ $<
$(BUILD)/bin/duktest: $(BUILD)/duktape/duktest.o $(SDK)/crt0.o $(SDK)/libduktape.a $(SDK)/libm.a $(SDK)/libc.a $(SDK)/user.ld
	$(Q)mkdir -p $(@D)
	$(call quiet,LD,$@)
	$(Q)$(SMALL_LINK) -s --gc-sections -T $(SDK)/user.ld -o $@ $(SDK)/crt0.o $< $(SDK)/libduktape.a $(SDK)/libm.a $(SDK)/libc.a
.PHONY: check-duktape
check-duktape:
	$(Q)mkdir -p $(BUILD)
	$(Q)$(HOSTCC) -O2 -fno-builtin -I$(DUKTAPE) usr/bin/duktest.c $(DUKTAPE)/duktape.c $(wildcard $(DUKTAPE)/libm/*.c) -lm -o $(BUILD)/duktape-host-test
	$(Q)$(BUILD)/duktape-host-test
