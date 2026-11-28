# Project9 contributions are under ISC. See LICENSE for scope and upstream terms.
JENT := usr/crypto/jitterentropy
JENT_SRC := $(wildcard $(JENT)/src/*.c $(JENT)/arch/*.c)
JENT_OBJ := $(patsubst $(JENT)/%.c,$(BUILD)/jitterentropy/%.o,$(JENT_SRC))
JENT_FLAGS := -I$(JENT) -I$(JENT)/src -DJENT_BAREMETAL -U__linux__ -U__linux -Ulinux -D__project9__ -DEOPNOTSUPP=ENOSYS -O0 -g0 -std=gnu11
SDK_FILES += $(SDK)/libjitterentropy.a $(SDK)/include/jitterentropy.h $(SDK)/libjitterentropy-LICENSE.bsd
$(BUILD)/jitterentropy/%.o: $(JENT)/%.c $(shell find $(JENT) -name '*.h') $(SDK)/include/.ready
	$(Q)mkdir -p $(@D)
	$(Q)$(CC) $(SDK_CFLAGS) $(JENT_FLAGS) -c -o $@ $<
$(SDK)/libjitterentropy.a: $(JENT_OBJ)
	$(Q)rm -f $@
	$(Q)$(AR) rcs $@ $^
$(SDK)/include/jitterentropy.h: $(JENT)/jitterentropy.h $(SDK)/include/.ready
	$(Q)cp $< $@
$(SDK)/libjitterentropy-LICENSE.bsd: $(JENT)/NOTICE.bsd
	$(Q)mkdir -p $(@D)
	$(Q)cp $< $@
$(BUILD)/jitterentropy/jitterseed.o: usr/bin/jitterseed.c $(JENT)/jitterentropy.h $(SDK)/include/.ready
	$(Q)mkdir -p $(@D)
	$(Q)$(CC) $(SDK_CFLAGS) $(JENT_FLAGS) -c -o $@ $<
$(BUILD)/bin/jitterseed: $(BUILD)/jitterentropy/jitterseed.o $(SDK)/crt0.o $(SDK)/libjitterentropy.a $(SDK)/libc.a $(SDK)/user.ld
	$(Q)mkdir -p $(@D)
	$(call quiet,LD,$@)
	$(Q)$(SMALL_LINK) -s --gc-sections -T $(SDK)/user.ld -o $@ $(SDK)/crt0.o $< $(SDK)/libjitterentropy.a $(SDK)/libc.a
