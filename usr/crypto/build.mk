# Project9 contributions are under ISC. See LICENSE for scope and upstream terms.
BEARSSL := usr/crypto/bearssl
BEARSSL_SRC := $(wildcard $(BEARSSL)/src/*.c $(BEARSSL)/src/*/*.c)
BEARSSL_OBJ := $(patsubst $(BEARSSL)/src/%.c,$(BUILD)/bearssl/%.o,$(BEARSSL_SRC))
BEARSSL_FLAGS := -DBR_USE_UNIX_TIME=1 -DBR_USE_URANDOM=0 -DBR_USE_GETENTROPY=1 -DBR_USE_WIN32_RAND=0 -DBR_RDRAND=0 -DBR_AES_X86NI=0 -DBR_SSE2=0 -DBR_64=0
SDK_FILES += $(SDK)/libbearssl.a $(SDK)/BearSSL-LICENSE.txt $(BUILD)/bearssl/headers.ready
$(BUILD)/bearssl/%.o: $(BEARSSL)/src/%.c $(SDK)/include/.ready $(wildcard $(BEARSSL)/inc/*.h $(BEARSSL)/src/*.h)
	$(Q)mkdir -p $(@D)
	$(Q)$(CC) $(SDK_CFLAGS) -Os -g0 -I$(BEARSSL)/inc -I$(BEARSSL)/src $(BEARSSL_FLAGS) -c -o $@ $<
$(SDK)/libbearssl.a: $(BEARSSL_OBJ)
	$(call quiet,AR,$@)
	$(Q)rm -f $@
	$(Q)$(AR) rcs $@ $^
$(SDK)/BearSSL-LICENSE.txt: $(BEARSSL)/LICENSE.txt
	$(Q)mkdir -p $(@D)
	$(Q)cp $< $@
$(BUILD)/bearssl/headers.ready: $(wildcard $(BEARSSL)/inc/*.h) $(SDK)/include/.ready
	$(Q)mkdir -p $(@D) $(SDK)/include/bearssl
	$(Q)cp $(BEARSSL)/inc/*.h $(SDK)/include/bearssl/
	$(Q)touch $@
$(BUILD)/netuser/httpsget.o: usr/bin/httpsget.c $(SDK)/include/.ready $(BUILD)/bearssl/headers.ready
	$(Q)mkdir -p $(@D)
	$(call quiet,CC,$@)
	$(Q)$(CC) $(SDK_CFLAGS) -I$(BEARSSL)/inc -c -o $@ $<
$(BUILD)/bin/httpsget: $(BUILD)/netuser/httpsget.o $(SDK)/crt0.o $(SDK)/libbearssl.a $(SDK)/libc.a $(SDK)/user.ld
	$(Q)mkdir -p $(@D)
	$(call quiet,LD,$@)
	$(Q)$(SMALL_LINK) -s --gc-sections -T $(SDK)/user.ld -o $@ $(SDK)/crt0.o $< $(SDK)/libbearssl.a $(SDK)/libc.a
