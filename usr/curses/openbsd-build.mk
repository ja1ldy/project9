# Project9 contributions are under ISC. See LICENSE for scope and upstream terms.
OBC := usr/curses/openbsd
OBC_SRC := $(shell cat $(OBC)/sources.list)
OBC_OBJ := $(addprefix $(BUILD)/openbsd-curses/,$(OBC_SRC:.c=.o))
OBC_HEADERS := curses.h term.h ncurses_dll.h unctrl.h termcap.h
SDK_FILES += $(SDK)/libcurses.a $(SDK)/libopenbsd-curses.a $(SDK)/OpenBSD-curses-LICENSE.txt $(BUILD)/openbsd-curses/headers.ready
$(BUILD)/openbsd-curses/%.o: $(OBC)/%.c $(SDK)/include/.ready $(wildcard $(OBC)/*.h) $(OBC)/generated/init_keytry.h
	$(Q)mkdir -p $(@D)
	$(Q)$(CC) -I$(OBC) -I$(OBC)/generated $(SDK_CFLAGS) -Os -g0 -DNDEBUG -DNCURSES_WIDECHAR=0 -c -o $@ $<
$(SDK)/libopenbsd-curses.a: $(OBC_OBJ)
	$(call quiet,AR,$@)
	$(Q)rm -f $@
	$(Q)$(AR) rcs $@ $^
$(BUILD)/openbsd-curses/headers.ready: $(addprefix $(OBC)/,$(OBC_HEADERS)) $(SDK)/include/.ready
	$(Q)mkdir -p $(@D) $(SDK)/include/openbsd-curses
	$(Q)cp $(addprefix $(OBC)/,$(OBC_HEADERS)) $(SDK)/include/openbsd-curses/
	$(Q)touch $@
$(SDK)/OpenBSD-curses-LICENSE.txt: rootfs/usr/share/doc/OpenBSD-curses-LICENSE.txt
	$(Q)mkdir -p $(@D)
	$(Q)cp $< $@
$(BUILD)/openbsd-curses/cursestest.o: usr/bin/cursestest.c $(SDK)/include/.ready $(BUILD)/openbsd-curses/headers.ready
	$(Q)mkdir -p $(@D)
	$(call quiet,CC,$@)
	$(Q)$(CC) -I$(OBC) $(SDK_CFLAGS) -DNCURSES_WIDECHAR=0 -c -o $@ $<
$(BUILD)/bin/cursestest: $(BUILD)/openbsd-curses/cursestest.o $(SDK)/crt0.o $(SDK)/libopenbsd-curses.a $(SDK)/libc.a $(SDK)/user.ld
	$(Q)mkdir -p $(@D)
	$(call quiet,LD,$@)
	$(Q)$(SMALL_LINK) -s --gc-sections -T $(SDK)/user.ld -o $@ $(SDK)/crt0.o $< $(SDK)/libopenbsd-curses.a $(SDK)/libc.a

$(SDK)/libcurses.a: $(SDK)/libopenbsd-curses.a
	$(call quiet,COPY,$@)
	$(Q)cp $< $@
