# Project9 contributions are under ISC. See LICENSE for scope and upstream terms.
ifneq ($(X11_SERVER),)
NSAPP := usr/netsurf/browser
NSAPP_GEN := $(NSAPP)/p9-generated
NSAPP_DIRS := desktop utils utils/http utils/nsurl content/fetchers/about content/fetchers/file content/handlers/css content/handlers/html content/handlers/text frontends/framebuffer/fbtk
NSAPP_SRC := $(foreach d,$(NSAPP_DIRS),$(wildcard $(NSAPP)/$(d)/*.c))
NSAPP_SRC += $(addprefix $(NSAPP)/content/,content.c content_factory.c fetch.c hlcache.c llcache.c mimesniff.c textsearch.c urldb.c no_backing_store.c)
NSAPP_SRC += $(addprefix $(NSAPP)/content/fetchers/,data.c resource.c curl.c)
NSAPP_SRC += $(addprefix $(NSAPP)/content/handlers/image/,image.c image_cache.c bmp.c gif.c ico.c jpeg.c nssprite.c png.c webp.c)
NSAPP_SRC += $(addprefix $(NSAPP)/content/handlers/javascript/,fetcher.c content.c duktape/dukky.c)
NSAPP_SRC += $(addprefix $(NSAPP)/frontends/framebuffer/,gui.c framebuffer.c schedule.c bitmap.c fetch.c findfile.c corewindow.c local_history.c clipboard.c font_internal.c)
NSAPP_SRC += $(wildcard $(NSAPP_GEN)/*.c $(NSAPP_GEN)/duktape/*.c)
NSAPP_OBJ := $(patsubst $(NSAPP)/%.c,$(BUILD)/netsurf-app/%.o,$(NSAPP_SRC))
NSAPP_LIBS := $(addprefix $(SDK)/,libnsfb.a libX11.a libduktape.a libdom.a libhubbub.a libcss.a libparserutils.a libwapcaplet.a libnsbmp.a libnsgif.a librosprite.a libnspsl.a libnsutils.a libutf8proc.a libiconv.a libcurl.a libssl.a libcrypto.a libpng.a libjpeg.a libwebp.a libz.a libm.a libc.a)
NSAPP_FLAGS := -I$(NSAPP) -I$(NSAPP)/include -I$(NSAPP)/frontends -I$(NSAPP)/content/handlers -I$(NSAPP_GEN) -Dnsframebuffer -Dsmall -D_POSIX_C_SOURCE=200809L -D_DEFAULT_SOURCE -D_GNU_SOURCE -D__project9__ -DSTMTEXPR=1 -DWITH_CURL -DWITH_OPENSSL -DWITH_UTF8PROC -DWITH_WEBP -DWITH_PNG -DWITH_BMP -DWITH_GIF -DWITH_JPEG -DWITH_NSSPRITE -DWITH_NSPSL -DDUK_OPT_HAVE_CUSTOM_H -include strings.h
NSAPP_FLAGS += '-DNETSURF_HOMEPAGE="about:welcome"' '-DNETSURF_FB_RESPATH="/usr/local/share/netsurf"' '-DNETSURF_FB_FONTPATH="/usr/share/fonts"' '-DNETSURF_UA_FORMAT_STRING="Mozilla/5.0 (%s) NetSurf/%d.%d"' '-DNETSURF_BUILTIN_LOG_FILTER="(level:WARNING || cat:jserrors)"' '-DNETSURF_BUILTIN_VERBOSE_FILTER="(level:VERBOSE || cat:jserrors)"'
$(BUILD)/netsurf-app/%.o: $(NSAPP)/%.c $(NSAPP)/p9-build.mk $(SDK)/include/.ready | $(SDK_FILES)
	$(Q)mkdir -p $(@D)
	$(call quiet,CC,$@)
	$(Q)$(CC) $(SDK_CFLAGS) $(NSAPP_FLAGS) -O2 -g0 -Werror=implicit-function-declaration -Werror=incompatible-pointer-types -c -o $@ $<
-include $(NSAPP_OBJ:.o=.d)
$(BUILD)/bin/netsurf: $(NSAPP_OBJ) $(NSAPP_LIBS) $(SDK)/crt0.o $(SDK)/user.ld
	$(Q)mkdir -p $(@D)
	$(call quiet,LD,$@)
	$(Q)$(SMALL_LINK) -s --gc-sections -T $(SDK)/user.ld -o $@ $(SDK)/crt0.o $(NSAPP_OBJ) --start-group $(NSAPP_LIBS) --end-group
.PHONY: check-netsurf-schedule
check-netsurf-schedule:
	$(Q)mkdir -p $(BUILD)
	$(Q)$(HOSTCC) -O2 -Wall -I$(NSAPP) -I$(NSAPP)/frontends tools/netsurf-schedule-test.c $(NSAPP)/frontends/framebuffer/schedule.c -o $(BUILD)/netsurf-schedule-test
	$(Q)$(BUILD)/netsurf-schedule-test
endif

ifdef X11_SERVER
NETSURF_NOTICES := $(filter %LICENSE.txt %LICENSE.md %COPYING %COPYING.LIB %PATENTS.txt %LICENSES.txt,$(SDK_FILES))
.PHONY: netsurf-package
netsurf-package: $(BUILD)/bin/netsurf $(NETSURF_NOTICES) $(BUILD)/x11/NOTICES
	$(Q)git diff HEAD --quiet || { echo 'commit tracked source changes before packaging netsurf' >&2; exit 1; }
	$(Q)set -e; \
	  mkdir -p '$(BUILD)/packages'; \
	  tmp=$$(mktemp -d '$(BUILD)/.netsurf-package.XXXXXX'); \
	  trap 'rm -rf "$$tmp"' 0; \
	  local="$$tmp/root/usr/local"; \
	  mkdir -p "$$local/bin" "$$local/share/netsurf" "$$local/share/doc/netsurf"; \
	  cp '$(BUILD)/bin/netsurf' "$$local/bin/"; \
	  chmod 755 "$$local/bin/netsurf"; \
	  cp usr/netsurf/resources/* "$$local/share/netsurf/"; \
	  cp usr/netsurf/netsurf.1 usr/netsurf/browser/COPYING LICENSE $(NETSURF_NOTICES) '$(BUILD)/x11/NOTICES' "$$local/share/doc/netsurf/"; \
	  revision=$$(git rev-parse HEAD); \
	  printf 'source: https://github.com/ja1ldy/project9/tree/%s\nbuild: make ARCH=i386 PKSH=legacy netsurf-package\n' "$$revision" > "$$local/share/doc/netsurf/SOURCE"; \
	  $(PYTHON) tools/mkpkg.py "$$tmp/root" netsurf 3.11 "$$tmp/netsurf-3.11-i386.tar.gz"; \
	  mv "$$tmp/netsurf-3.11-i386.tar.gz" '$(BUILD)/packages/'
endif
