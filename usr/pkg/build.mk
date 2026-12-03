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
PKG_FRONTENDS := pkg_add pkg_info pkg_check pkg_delete
$(addprefix $(BUILD)/pkg/,$(addsuffix -frontend.o,$(PKG_FRONTENDS))): $(BUILD)/pkg/%-frontend.o: usr/pkg/frontend.c $(SDK)/include/.ready
	$(Q)mkdir -p $(@D)
	$(call quiet,CC,$@)
	$(Q)$(CC) $(SDK_CFLAGS) -Wextra -Werror -DPKG_COMMAND=\"$*\" -c -o $@ $<
$(addprefix $(BUILD)/bin/,$(PKG_FRONTENDS)): $(BUILD)/bin/%: $(BUILD)/pkg/%-frontend.o $(SDK)/crt0.o $(SDK)/libc.a $(SDK)/user.ld
	$(Q)mkdir -p $(@D)
	$(call quiet,LD,$@)
	$(Q)$(SMALL_LINK) -s --gc-sections -T $(SDK)/user.ld -o $@ $(SDK)/crt0.o $< $(SDK)/libc.a
.PHONY: check-pkg-plan
check-pkg-plan: $(BUILD)/host-bearssl/libbearssl.a
	$(Q)$(HOSTCC) -DPKG_HOST_TEST -O2 -Wall -Wextra -Werror -I$(BEARSSL)/inc $(PKG_PLAN_SRC) $< -lz -o $(BUILD)/pkgplan-host
	$(Q)$(HOSTCC) -DPKG_HOST_TEST -O2 -Wall -Wextra -Werror -I$(BEARSSL)/inc $(PKG_PLAN_SRC) tools/pkg-cancel-test.c $< -lz -Wl,--wrap=write -o $(BUILD)/pkgplan-cancel-host
	$(Q)$(PYTHON) tools/pkg-plan-test.py $(BUILD)/pkgplan-host $(BUILD)/pkgplan-cancel-host
	$(Q)$(HOSTCC) -O2 -Wall -Wextra -Werror -DPKG_COMMAND=\"pkg_add\" tools/pkg-frontend-test.c -Wl,--wrap=lstat,--wrap=geteuid,--wrap=execve -o $(BUILD)/pkg-frontend-test
	$(Q)$(BUILD)/pkg-frontend-test
