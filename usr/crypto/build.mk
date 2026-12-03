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
$(BUILD)/netuser/https-client.o: usr/crypto/https-client.c usr/crypto/https-client.h usr/bin/netclient.h $(SDK)/include/.ready $(BUILD)/bearssl/headers.ready
	$(Q)mkdir -p $(@D)
	$(call quiet,CC,$@)
	$(Q)$(CC) $(SDK_CFLAGS) -I$(BEARSSL)/inc -c -o $@ $<

$(BUILD)/netuser/httpsget.o $(BUILD)/netuser/pkgfetch.o $(BUILD)/netuser/pkgverify.o: $(BUILD)/netuser/%.o: usr/bin/%.c usr/crypto/https-client.h $(SDK)/include/.ready $(BUILD)/bearssl/headers.ready
	$(Q)mkdir -p $(@D)
	$(call quiet,CC,$@)
	$(Q)$(CC) $(SDK_CFLAGS) -I$(BEARSSL)/inc -c -o $@ $<

$(BUILD)/bin/httpsget $(BUILD)/bin/pkgfetch: $(BUILD)/netuser/https-client.o
$(BUILD)/bin/httpsget $(BUILD)/bin/pkgfetch $(BUILD)/bin/pkgverify: $(BUILD)/bin/%: $(BUILD)/netuser/%.o $(SDK)/crt0.o $(SDK)/libbearssl.a $(SDK)/libc.a $(SDK)/user.ld
	$(Q)mkdir -p $(@D)
	$(call quiet,LD,$@)
	$(Q)$(SMALL_LINK) -s --gc-sections -T $(SDK)/user.ld -o $@ $(SDK)/crt0.o $(filter $(BUILD)/netuser/%.o,$^) $(SDK)/libbearssl.a $(SDK)/libc.a

# host fixtures use the same crypto sources as the guest
HOST_BEARSSL_OBJ := $(patsubst $(BEARSSL)/src/%.c,$(BUILD)/host-bearssl/%.o,$(BEARSSL_SRC))
$(BUILD)/host-bearssl/%.o: $(BEARSSL)/src/%.c $(wildcard $(BEARSSL)/inc/*.h $(BEARSSL)/src/*.h)
	$(Q)mkdir -p $(@D)
	$(Q)$(HOSTCC) -O2 -I$(BEARSSL)/inc -I$(BEARSSL)/src $(BEARSSL_FLAGS) -c -o $@ $<
$(BUILD)/host-bearssl/libbearssl.a: $(HOST_BEARSSL_OBJ)
	$(Q)rm -f $@
	$(Q)ar rcs $@ $^

.PHONY: check-pkg
check-pkg: $(BUILD)/host-bearssl/libbearssl.a
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -Werror -I$(BEARSSL)/inc usr/bin/httpsget.c usr/crypto/https-client.c $< -o $(BUILD)/httpsget-host
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -Werror -I$(BEARSSL)/inc usr/bin/pkgfetch.c usr/crypto/https-client.c $< -o $(BUILD)/pkgfetch-host
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -Werror -I$(BEARSSL)/inc usr/bin/pkgverify.c $< -o $(BUILD)/pkgverify-host
	$(Q)$(PYTHON) tools/httpsget-test.py $(BUILD)/httpsget-host $(BUILD)/pkgfetch-host $(BUILD)/pkgverify-host
