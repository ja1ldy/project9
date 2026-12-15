NVI_PORT := usr/editors/nvi
NVI_VENDOR := $(NVI_PORT)/vendor/nvi2-2.2.2
NVI_DB := $(NVI_VENDOR)/db.1.85
NVI_OUT := $(BUILD)/nvi
NVI_DB_DIRS := btree db hash mpool recno
NVI_DB_SRCS := $(foreach d,$(NVI_DB_DIRS),$(wildcard $(NVI_DB)/$(d)/*.c))
NVI_DB_OBJS := $(patsubst $(NVI_DB)/%.c,$(NVI_OUT)/db/%.o,$(NVI_DB_SRCS))
NVI_DB_CFLAGS = $(SDK_CFLAGS) -std=gnu11 -Os -D__project9__ -D__DBINTERFACE_PRIVATE -I$(NVI_PORT)/compat -I$(NVI_DB)/include -I$(NVI_DB)/hash -include $(NVI_PORT)/compat/db-port.h

.PHONY: nvi-db nvi-db-test
nvi-db: $(NVI_OUT)/libdb.a
nvi-db-test: $(NVI_OUT)/db-test

$(NVI_DB_OBJS): $(NVI_OUT)/db/%.o: $(NVI_DB)/%.c $(SDK)/include/.ready $(NVI_PORT)/build.mk $(wildcard $(NVI_PORT)/compat/*.h) $(wildcard $(NVI_PORT)/compat/sys/*.h) $(wildcard $(NVI_DB)/include/*.h) $(foreach d,$(NVI_DB_DIRS),$(wildcard $(NVI_DB)/$(d)/*.h))
	$(Q)mkdir -p $(@D)
	$(call quiet,CC,$@)
	$(Q)$(CC) $(NVI_DB_CFLAGS) -c -o $@ $<

$(NVI_OUT)/db-port.o: $(NVI_PORT)/compat/db-port.c $(NVI_PORT)/compat/db-port.h $(SDK)/include/.ready
	$(Q)mkdir -p $(@D)
	$(Q)$(CC) $(NVI_DB_CFLAGS) -c -o $@ $<

$(NVI_OUT)/temp.o: usr/x11/apps/compat/xrdb-temp.c $(SDK)/include/.ready
	$(Q)mkdir -p $(@D)
	$(Q)$(CC) $(SDK_CFLAGS) -Os -c -o $@ $<

$(NVI_OUT)/libdb.a: $(NVI_DB_OBJS) $(NVI_OUT)/db-port.o $(NVI_PORT)/build.mk
	$(call quiet,AR,$@)
	$(Q)rm -f $@
	$(Q)$(AR) rcs $@ $(filter %.o,$^)

$(NVI_OUT)/db-test.o: $(NVI_PORT)/tests/db-test.c $(SDK)/include/.ready $(NVI_DB)/include/db.h
	$(Q)mkdir -p $(@D)
	$(Q)$(CC) $(SDK_CFLAGS) -Os -D__project9__ -I$(NVI_DB)/include -c -o $@ $<

$(NVI_OUT)/db-test: $(NVI_OUT)/db-test.o $(NVI_OUT)/libdb.a $(SDK)/crt0.o $(SDK)/libc.a $(SDK)/user.ld
	$(call quiet,LD,$@)
	$(Q)$(SMALL_LINK) -s --gc-sections -T $(SDK)/user.ld -o $@ $(SDK)/crt0.o $< $(NVI_OUT)/libdb.a $(SDK)/libc.a

.PHONY: check-nvi-db
check-nvi-db:
	$(Q)mkdir -p $(NVI_OUT)/host
	$(Q)$(HOSTCC) -std=gnu11 -O2 -D__project9__ -D__DBINTERFACE_PRIVATE -I$(NVI_PORT)/compat -I$(NVI_DB)/include -I$(NVI_DB)/hash $(NVI_DB_SRCS) $(NVI_PORT)/tests/db-test.c -o $(NVI_OUT)/host/db-test
	$(Q)$(NVI_OUT)/host/db-test

NVI_EDITOR_DIRS := cl common ex vi
NVI_EDITOR_SRCS := $(foreach d,$(NVI_EDITOR_DIRS),$(wildcard $(NVI_VENDOR)/$(d)/*.c))
NVI_EDITOR_HDRS := $(foreach d,$(NVI_EDITOR_DIRS),$(wildcard $(NVI_VENDOR)/$(d)/*.h))
NVI_EDITOR_OBJS := $(patsubst $(NVI_VENDOR)/%.c,$(NVI_OUT)/editor/%.o,$(NVI_EDITOR_SRCS))
NVI_EDITOR_COMPAT := $(NVI_PORT)/compat/editor
NVI_EDITOR_FLAGS = -I$(NVI_EDITOR_COMPAT) -I$(NVI_OUT)/generated -I$(NVI_DB)/include -include $(NVI_EDITOR_COMPAT)/editor-port.h
NVI_EDITOR_DEPS := $(wildcard $(NVI_EDITOR_COMPAT)/*.h) $(wildcard $(NVI_EDITOR_COMPAT)/sys/*.h)

.PHONY: nvi check-nvi
nvi: $(NVI_OUT)/nvi

$(NVI_OUT)/generated/.ready: $(NVI_EDITOR_SRCS) $(NVI_EDITOR_HDRS) $(NVI_VENDOR)/README $(NVI_VENDOR)/common/options.awk $(NVI_VENDOR)/ex/ex.awk $(NVI_VENDOR)/files/pathnames.h.in $(NVI_PORT)/generate.py
	$(Q)$(PYTHON) $(NVI_PORT)/generate.py $(NVI_VENDOR) $(@D)
	$(Q)touch $@

$(NVI_EDITOR_OBJS): $(NVI_OUT)/editor/%.o: $(NVI_VENDOR)/%.c $(NVI_OUT)/generated/.ready $(NVI_EDITOR_DEPS) $(SDK)/include/.ready $(NVI_PORT)/build.mk
	$(Q)mkdir -p $(@D)
	$(call quiet,CC,$@)
	$(Q)$(CC) $(SDK_CFLAGS) $(NVI_EDITOR_FLAGS) -D__project9__ -Os -Wno-pointer-sign -Werror=implicit-function-declaration -c -o $@ $<

$(NVI_OUT)/editor-port.o: $(NVI_EDITOR_COMPAT)/editor-port.c $(NVI_EDITOR_DEPS) $(SDK)/include/.ready $(NVI_PORT)/build.mk
	$(Q)mkdir -p $(@D)
	$(Q)$(CC) $(SDK_CFLAGS) -D__project9__ -I$(NVI_EDITOR_COMPAT) -Os -Werror=implicit-function-declaration -c -o $@ $<

$(NVI_OUT)/nvi: $(NVI_EDITOR_OBJS) $(NVI_OUT)/editor-port.o $(NVI_OUT)/libdb.a $(SDK)/libcurses.a $(SDK)/libc.a $(SDK)/crt0.o $(SDK)/user.ld
	$(call quiet,LD,$@)
	$(Q)$(SMALL_LINK) -s --gc-sections -T $(SDK)/user.ld -o $@ $(SDK)/crt0.o $(NVI_EDITOR_OBJS) $(NVI_OUT)/editor-port.o $(NVI_OUT)/libdb.a $(SDK)/libcurses.a $(SDK)/libc.a

HOST_NVI_LIBS ?= -l:libncurses.so.6 -l:libtinfo.so.6
check-nvi: $(NVI_OUT)/generated/.ready check-nvi-db check-console-escape
	$(Q)mkdir -p $(NVI_OUT)/host/curses $(NVI_OUT)/host/db
	$(Q)cp $(addprefix usr/curses/openbsd/,curses.h term.h ncurses_dll.h unctrl.h termcap.h) $(NVI_OUT)/host/curses/
	$(Q)sed -i 's/^#define NCURSES_OPAQUE       0/#define NCURSES_OPAQUE       1/' $(NVI_OUT)/host/curses/curses.h
	$(Q)set -e; for f in $(NVI_DB_SRCS); do $(HOSTCC) -std=gnu11 -O2 -D__project9__ -D__DBINTERFACE_PRIVATE -I$(NVI_PORT)/compat -I$(NVI_DB)/include -I$(NVI_DB)/hash -c "$$f" -o "$(NVI_OUT)/host/db/$$(basename "$$f" .c).o"; done
	$(Q)$(HOSTCC) -D_GNU_SOURCE -DNCURSES_NOMACROS -DP9_NVI_CONSOLE_TEST -O2 -Wno-pointer-sign -Werror=implicit-function-declaration $(NVI_EDITOR_FLAGS) -I$(NVI_OUT)/host/curses $(NVI_EDITOR_SRCS) $(NVI_EDITOR_COMPAT)/editor-port.c $(NVI_OUT)/host/db/*.o $(HOST_NVI_LIBS) -o $(NVI_OUT)/host/nvi
	$(Q)$(PYTHON) $(NVI_PORT)/tests/editor-test.py $(NVI_OUT)/host/nvi $(BUILD)/console-escape-test
