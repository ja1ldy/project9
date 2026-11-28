# Project9 contributions are under ISC. See LICENSE for scope and upstream terms.
P9_SSL_SOURCE := usr/netsurf/deps/openssl
P9_SSL_BUILD := $(BUILD)/browser/openssl-x86
P9_SSL_FLAGS := -m32 -march=i486 -Os -ffunction-sections -fdata-sections -g0 -nostdinc -I$(abspath $(SDK)/include) -isystem $(shell $(CC) -print-file-name=include) -D__project9__ -DNO_SYSLOG -U__linux__ -U__linux -Ulinux -fno-pie -fno-stack-protector
P9_SSL_CONFIG := BSD-x86-elf no-shared no-threads no-dso no-async no-tests no-module no-engine no-devcryptoeng no-legacy no-quic no-http no-ktls no-afalgeng no-zlib no-sock --with-rand-seed=os --prefix=/usr --openssldir=/etc/ssl
P9_SSL_ARCHIVES := $(SDK)/libssl.a $(SDK)/libcrypto.a
SDK_FILES += $(P9_SSL_ARCHIVES) $(BUILD)/browser/openssl-headers.ready $(SDK)/OpenSSL-LICENSE.txt
$(P9_SSL_BUILD)/Makefile: $(P9_SSL_SOURCE)/Configure usr/netsurf/deps/openssl.mk $(SDK)/include/.ready
	$(Q)mkdir -p $(@D)
	$(call quiet,CONFIG,$@)
	$(Q)cd $(@D) && CC='$(CC)' AR='$(AR)' RANLIB='$(TOOLPREFIX)ranlib' perl $(abspath $(P9_SSL_SOURCE)/Configure) $(P9_SSL_CONFIG) $(P9_SSL_FLAGS)
$(P9_SSL_BUILD)/.built: $(P9_SSL_BUILD)/Makefile $(SDK)/include/.ready
	$(Q)$(MAKE) -C $(P9_SSL_BUILD) build_generated
	$(Q)$(MAKE) -C $(P9_SSL_BUILD) libcrypto.a libssl.a
	$(Q)touch $@
$(SDK)/libssl.a $(SDK)/libcrypto.a: $(SDK)/%: $(P9_SSL_BUILD)/.built
	$(Q)cp $(P9_SSL_BUILD)/$* $@
$(BUILD)/browser/openssl-headers.ready: $(P9_SSL_BUILD)/.built
	$(Q)mkdir -p $(SDK)/include/openssl
	$(Q)cp $(P9_SSL_SOURCE)/include/openssl/*.h $(SDK)/include/openssl/
	$(Q)cp $(P9_SSL_BUILD)/include/openssl/*.h $(SDK)/include/openssl/
	$(Q)touch $@
$(SDK)/OpenSSL-LICENSE.txt: $(P9_SSL_SOURCE)/LICENSE.txt
	$(Q)mkdir -p $(@D)
	$(Q)cp $< $@
$(BUILD)/browser/openssltest.o: usr/bin/openssltest.c $(BUILD)/browser/openssl-headers.ready
	$(Q)mkdir -p $(@D)
	$(Q)$(CC) $(SDK_CFLAGS) -Os -c -o $@ $<
$(BUILD)/bin/openssltest: $(BUILD)/browser/openssltest.o $(P9_SSL_ARCHIVES) $(SDK)/crt0.o $(SDK)/libc.a $(SDK)/libm.a $(SDK)/user.ld
	$(Q)mkdir -p $(@D)
	$(Q)$(SMALL_LINK) -s --gc-sections -T $(SDK)/user.ld -o $@ $(SDK)/crt0.o $< --start-group $(P9_SSL_ARCHIVES) $(SDK)/libm.a $(SDK)/libc.a --end-group
