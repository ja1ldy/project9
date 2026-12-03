# Project9 contributions are under ISC. See LICENSE for scope and upstream terms.
PKG_PLAN_SRC := usr/pkg/pkgplan.c usr/pkg/index.c usr/pkg/archive.c usr/pkg/state.c usr/pkg/install.c
PKG_PLAN_OBJ := $(patsubst usr/pkg/%.c,$(BUILD)/pkg/%.o,$(PKG_PLAN_SRC))
$(BUILD)/pkg/%.o: usr/pkg/%.c usr/pkg/format.h $(SDK)/include/.ready $(SDK)/include/zlib.h $(SDK)/include/zconf.h $(BUILD)/bearssl/headers.ready
	$(Q)mkdir -p $(@D)
	$(call quiet,CC,$@)
	$(Q)$(CC) $(SDK_CFLAGS) -I$(BEARSSL)/inc -Wextra -Werror -c -o $@ $<
$(BUILD)/bin/pkgplan: $(PKG_PLAN_OBJ) $(SDK)/crt0.o $(SDK)/libbearssl.a $(SDK)/libz.a $(SDK)/libc.a $(SDK)/user.ld
	$(Q)mkdir -p $(@D)
	$(call quiet,LD,$@)
	$(Q)$(SMALL_LINK) -s --gc-sections -T $(SDK)/user.ld -o $@ $(SDK)/crt0.o $(PKG_PLAN_OBJ) $(SDK)/libbearssl.a $(SDK)/libz.a $(SDK)/libc.a
$(BUILD)/bin/pkg_add $(BUILD)/bin/pkg_info $(BUILD)/bin/pkg_check $(BUILD)/bin/pkg_delete: $(BUILD)/bin/%: usr/pkg/%
	$(Q)mkdir -p $(@D)
	$(Q)cp $< $@
	$(Q)chmod 755 $@
.PHONY: check-pkg-plan
check-pkg-plan: $(BUILD)/host-bearssl/libbearssl.a
	$(Q)$(HOSTCC) -DPKG_HOST_TEST -O2 -Wall -Wextra -Werror -I$(BEARSSL)/inc $(PKG_PLAN_SRC) $< -lz -o $(BUILD)/pkgplan-host
	$(Q)$(PYTHON) tools/pkg-plan-test.py $(BUILD)/pkgplan-host
