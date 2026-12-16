# SPDX-License-Identifier: ISC
# Experimental native amd64 port; not installed until the ABI and writable FS are ready.
NVI := usr/editors/nvi
NVISRC := $(NVI)/vendor/nvi2-2.2.2
NVIDB := $(NVISRC)/db.1.85
NVI_OUT := $(BUILD)/nvi-amd64
NVI_DB_SRC := $(foreach d,btree db hash mpool recno,$(wildcard $(NVIDB)/$(d)/*.c))
NVI_DB_OBJ := $(patsubst $(NVIDB)/%.c,$(NVI_OUT)/db/%.o,$(NVI_DB_SRC))
NVI_EDITOR_SRC := $(foreach d,cl common ex vi,$(wildcard $(NVISRC)/$(d)/*.c))
NVI_EDITOR_OBJ := $(patsubst $(NVISRC)/%.c,$(NVI_OUT)/editor/%.o,$(NVI_EDITOR_SRC))
NVI_FLAGS := -nostdinc -isystem $(shell $(CC) -print-file-name=include) -I$(NVI)/amd64-compat -I$(NVI)/regex -Ilib/libc/include -Iinclude -I$(NVIDB)/include -std=gnu11 -Os -ffreestanding -fno-builtin -fno-pie -fno-pic -fno-stack-protector -m64 -mno-red-zone -ffunction-sections -fdata-sections -D__project9__ -Werror=implicit-function-declaration
$(NVI_OUT)/db/%.o: $(NVIDB)/%.c
	@mkdir -p $(@D)
	$(CC) $(NVI_FLAGS) -I$(NVI)/compat -I$(NVIDB)/hash -D__DBINTERFACE_PRIVATE -include $(NVI)/compat/db-port.h -c $< -o $@
$(NVI_OUT)/generated/.ready: $(NVI)/generate.py $(NVI_EDITOR_SRC)
	$(PYTHON) $(NVI)/generate.py $(NVISRC) $(@D)
	touch $@
$(NVI_OUT)/editor/%.o: $(NVISRC)/%.c $(NVI_OUT)/generated/.ready
	@mkdir -p $(@D)
	$(CC) -I$(OBC) $(NVI_FLAGS) -I$(NVI)/compat/editor -I$(NVI_OUT)/generated -I$(OBC) -Iusr/curses/compat -include $(NVI)/compat/editor/editor-port.h -Wno-pointer-sign -c $< -o $@
.PHONY: native-nvi-objects
native-nvi-objects: $(NVI_DB_OBJ) $(NVI_EDITOR_OBJ)
