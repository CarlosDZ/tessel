CC = gcc
MINGW ?= x86_64-w64-mingw32
WINE ?= env WINEDLLOVERRIDES=winemenubuilder.exe=d wine
VERSION = $(shell grep '^version=' metapkg | cut -d= -f2)

OUT ?= frost
ifeq ($(filter $(OUT),frost window),)
$(error OUT is frost or window)
endif

include deps.mk

SYSCONFDIR ?= /etc

TUNDRA_STD  = -std=c11
TUNDRA_DEFS = -D_GNU_SOURCE -DTESSEL_VERSION=\"$(VERSION)\"
TUNDRA_DEFS += $(if $(filter window,$(OUT)),-DTESSEL_WINDOW,-DTESSEL_FROST)
TUNDRA_DEFS += -DTESSEL_SYSCONF=\"$(SYSCONFDIR)\"
TUNDRA_INC  = -Isrc -Isrc/$(OUT) -I$(BUILD)/gen
TUNDRA_LINK =
TUNDRA_LIBS =

CFLAGS ?= -Wall -Wextra -O2

BUILD ?= build
TARGET ?= tessel
EXE ?=

ifeq ($(OUT),frost)
TUNDRA_LIBS = -ltundra-toa -ltundra-conf -lz
TOA_DEV ?= $(wildcard ../tundra-libtoa)
CONF_DEV ?= $(wildcard ../tundra-libconf)
DEV_BUILDS  = $(foreach d,$(TOA_DEV) $(CONF_DEV),$(abspath $(d))/build)
TUNDRA_INC += $(foreach d,$(TOA_DEV) $(CONF_DEV),-I$(d)/include)
TUNDRA_LIBS := $(DEV_BUILDS:%=-L%) $(DEV_BUILDS:%=-Wl,-rpath-link,%) \
               $(TUNDRA_LIBS)
empty :=
TEST_ENV = $(if $(DEV_BUILDS),LD_LIBRARY_PATH=$(subst $(empty) ,:,$(strip $(DEV_BUILDS))))
else
DEPS ?= build/deps
TOA_SRC ?= $(DEPS)/tundra-libtoa-$(TOA_VERSION)
CONF_SRC ?= $(DEPS)/tundra-libconf-$(CONF_VERSION)
WUFFS_SRC ?= $(DEPS)/wuffs-$(WUFFS_VERSION)
DRAW_SRC ?= $(DEPS)/tundra-libdraw-$(DRAW_VERSION)
SDL_SRC ?= $(DEPS)/SDL3-$(SDL_VERSION)
PIXMAN_SRC ?= $(DEPS)/pixman-$(PIXMAN_VERSION)
FT_SRC ?= $(DEPS)/freetype-$(FT_VERSION)
ZLIB_SRC ?= $(DEPS)/zlib-$(ZLIB_VERSION)
DEJAVU_SRC ?= $(DEPS)/dejavu-$(DEJAVU_VERSION)
TERMINUS_SRC ?= $(DEPS)/terminus-font-$(TERMINUS_VERSION)
WUFFS_LICENSE ?= $(DEPS)/wuffs-license-$(WUFFS_VERSION)
FETCHED = $(filter $(DEPS)/%,$(TOA_SRC) $(CONF_SRC) $(WUFFS_SRC) $(DRAW_SRC) \
          $(SDL_SRC) $(PIXMAN_SRC) $(FT_SRC) $(ZLIB_SRC) $(DEJAVU_SRC) \
          $(TERMINUS_SRC))
OBJCOPY ?= $(patsubst %gcc,%objcopy,$(CC))
SDL_PREFIX = $(BUILD)/sdl
SDL_LIB = $(SDL_PREFIX)/lib/libSDL3.a
PIXMAN_GEN = $(BUILD)/gen/pixman
TUNDRA_INC += -I$(TOA_SRC)/include -I$(CONF_SRC)/include -I$(DRAW_SRC)/include \
              -I$(SDL_PREFIX)/include -I$(ZLIB_SRC) -isystem $(WUFFS_SRC)
LIB_INC  = -I$(TOA_SRC)/include -I$(TOA_SRC)/src -I$(CONF_SRC)/include \
           -I$(DRAW_SRC)/include -I$(DRAW_SRC)/src -I$(PIXMAN_SRC)/pixman \
           -I$(PIXMAN_GEN) -I$(FT_SRC)/include -I$(ZLIB_SRC) -isystem $(WUFFS_SRC)
LIB_DEFS = -D_GNU_SOURCE -DTTOA_VERSION=\"$(TOA_VERSION)\" \
           -DTCONF_VERSION=\"$(CONF_VERSION)\" -DTDRAW_VERSION=\"$(DRAW_VERSION)\" \
           -DTDRAW_CONF_DIR=\"$(SYSCONFDIR)/tundra\"
TOA_OBJS = $(patsubst %,$(BUILD)/lib/toa/%.o,compile frame png toa toap version)
CONF_OBJS = $(BUILD)/lib/conf/parse.o
DRAW_OBJS = $(patsubst %,$(BUILD)/lib/draw/%.o,art canvas decode files font \
            image shape theme version)
ZLIB_OBJS = $(patsubst %,$(BUILD)/lib/z/%.o,adler32 compress crc32 deflate \
            inffast inflate inftrees trees uncompr zutil)
FT_OBJS = $(patsubst %,$(BUILD)/lib/ft/%.o,base/ftsystem base/ftinit \
          base/ftdebug base/ftbase base/ftbitmap base/ftglyph base/ftmm \
          gzip/ftgzip sfnt/sfnt bdf/bdf \
          truetype/truetype smooth/smooth raster/raster psnames/psnames \
          autofit/autofit)
PIXMAN_C = pixman pixman-access pixman-access-accessors pixman-arm \
           pixman-bits-image pixman-combine32 pixman-combine-float \
           pixman-conical-gradient pixman-edge pixman-edge-accessors \
           pixman-fast-path pixman-filter pixman-glyph pixman-general \
           pixman-gradient-walker pixman-image pixman-implementation \
           pixman-linear-gradient pixman-matrix pixman-mips pixman-noop \
           pixman-ppc pixman-radial-gradient pixman-region16 \
           pixman-region32 pixman-region64f pixman-riscv pixman-solid-fill \
           pixman-timer pixman-trap pixman-utils pixman-x86
PIXMAN_OBJS = $(PIXMAN_C:%=$(BUILD)/lib/pixman/%.o) \
              $(BUILD)/lib/pixman/pixman-sse2.o $(BUILD)/lib/pixman/pixman-ssse3.o
EMBED_OBJ = $(BUILD)/lib/embed.o
LIB_OBJS = $(TOA_OBJS) $(CONF_OBJS) $(DRAW_OBJS) $(PIXMAN_OBJS) $(FT_OBJS) \
           $(ZLIB_OBJS) $(EMBED_OBJ)
ifneq ($(findstring mingw,$(CC)),)
SDL_CMAKE_SYS = -DCMAKE_SYSTEM_NAME=Windows \
                -DCMAKE_CXX_COMPILER=$(MINGW)-g++ \
                -DCMAKE_RC_COMPILER=$(MINGW)-windres
TUNDRA_LIBS = $(SDL_LIB) -lm -lkernel32 -luser32 -lgdi32 -lwinmm -limm32 \
              -lole32 -loleaut32 -lversion -luuid -ladvapi32 -lsetupapi \
              -lshell32 -lcomdlg32
RES_OBJ = $(BUILD)/res.o
else
SDL_CMAKE_SYS =
TUNDRA_LIBS = $(SDL_LIB) -lm -ldl -lpthread -lrt
endif
SDL_CMAKE = -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=$(CC) \
            -DCMAKE_INSTALL_PREFIX=$(abspath $(SDL_PREFIX)) \
            -DCMAKE_INSTALL_LIBDIR=lib -DSDL_SHARED=OFF -DSDL_STATIC=ON \
            -DSDL_TEST_LIBRARY=OFF -DSDL_TESTS=OFF -DSDL_EXAMPLES=OFF \
            -DSDL_AUDIO=OFF -DSDL_GPU=OFF -DSDL_CAMERA=OFF -DSDL_JOYSTICK=OFF \
            -DSDL_HAPTIC=OFF -DSDL_HIDAPI=OFF -DSDL_POWER=OFF -DSDL_SENSOR=OFF \
            -DSDL_TRAY=OFF -DSDL_VULKAN=OFF -DSDL_LIBURING=OFF \
            $(SDL_CMAKE_SYS)
endif

SRCS = $(wildcard src/*.c src/$(OUT)/*.c)
HDRS = $(wildcard src/*.h src/$(OUT)/*.h)
GEN = $(BUILD)/gen
LANGS = lang/en $(filter-out lang/en,$(sort $(wildcard lang/*)))
ICON_SRCS = $(sort $(wildcard icons/*.toas))
GENS = $(GEN)/text-ids.h $(GEN)/text-langs.c $(GEN)/icon-art.c
OBJS = $(SRCS:src/%.c=$(BUILD)/%.o) $(GEN)/text-langs.o $(GEN)/icon-art.o
DEPFILES = $(OBJS:.o=.d) $(LIB_OBJS:.o=.d)

all: $(TARGET)

$(TARGET): $(OBJS) $(LIB_OBJS) $(RES_OBJ)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(LDFLAGS) $(TUNDRA_LINK) -o $@ $(OBJS) $(LIB_OBJS) \
		$(RES_OBJ) $(TUNDRA_LIBS)

comma := ,
WINDRES ?= $(MINGW)-windres

$(GEN)/version.h: metapkg
	@mkdir -p $(dir $@)
	printf '#define TESSEL_VERSION "%s"\n#define TESSEL_VERSION_RC %s,0\n' \
		'$(VERSION)' '$(subst _,$(comma),$(subst .,$(comma),$(VERSION)))' > $@

$(BUILD)/res.o: pkg/windows/tessel.rc pkg/windows/tessel.ico \
		pkg/windows/tessel.manifest $(GEN)/version.h
	$(WINDRES) -I pkg/windows -I $(GEN) pkg/windows/tessel.rc -o $@

$(BUILD)/%.o: src/%.c | $(FETCHED) $(SDL_LIB)
	@mkdir -p $(dir $@)
	$(CC) $(TUNDRA_STD) $(CPPFLAGS) $(CFLAGS) $(TUNDRA_INC) $(TUNDRA_DEFS) \
		-MMD -MP -c $< -o $@

$(GEN)/text-langs.o: $(GEN)/text-langs.c
	$(CC) $(TUNDRA_STD) $(CPPFLAGS) $(CFLAGS) $(TUNDRA_INC) $(TUNDRA_DEFS) \
		-c $< -o $@

$(GEN)/icon-art.o: $(GEN)/icon-art.c src/icons.h
	$(CC) $(TUNDRA_STD) $(CPPFLAGS) $(CFLAGS) $(TUNDRA_INC) $(TUNDRA_DEFS) \
		-Isrc -c $< -o $@

$(GEN)/icon-art.c: $(ICON_SRCS) Makefile
	@mkdir -p $(dir $@)
	{ printf '#include "icons.h"\n\nconst struct icon_src icon_srcs[] = {\n'; \
	for f in $(ICON_SRCS); do n=$${f##*/}; printf '{"%s",\n' "$${n%.toas}"; \
	sed 's/\\/\\\\/g; s/"/\\"/g; s/^/"/; s/$$/\\n"/' "$$f"; \
	printf '},\n'; done; \
	printf '};\n\nconst int icon_nsrcs = %d;\n' $(words $(ICON_SRCS)); \
	} > $@.tmp && mv $@.tmp $@

$(GEN)/text-ids.h: lang/en tools/text.sh
	@mkdir -p $(dir $@)
	sh tools/text.sh h lang/en > $@.tmp && mv $@.tmp $@

$(GEN)/text-langs.c: $(LANGS) tools/text.sh
	@mkdir -p $(dir $@)
	sh tools/text.sh c $(LANGS) > $@.tmp && mv $@.tmp $@

$(TOA_OBJS): $(BUILD)/lib/toa/%.o: | $(FETCHED)
	@mkdir -p $(dir $@)
	$(CC) $(TUNDRA_STD) $(CPPFLAGS) $(CFLAGS) -Wno-attributes $(LIB_INC) \
		$(LIB_DEFS) -MMD -MP -c $(TOA_SRC)/src/$*.c -o $@
	$(if $(filter png,$*),$(OBJCOPY) --keep-global-symbol=toa_png_decode $@)

$(CONF_OBJS): $(BUILD)/lib/conf/%.o: | $(FETCHED)
	@mkdir -p $(dir $@)
	$(CC) $(TUNDRA_STD) $(CPPFLAGS) $(CFLAGS) $(LIB_INC) $(LIB_DEFS) \
		-MMD -MP -c $(CONF_SRC)/src/$*.c -o $@

ifeq ($(OUT),window)
$(DRAW_OBJS): $(BUILD)/lib/draw/%.o: | $(FETCHED) $(PIXMAN_GEN)/pixman-version.h
	@mkdir -p $(dir $@)
	$(CC) $(TUNDRA_STD) $(CPPFLAGS) $(CFLAGS) $(LIB_INC) $(LIB_DEFS) \
		-MMD -MP -c $(DRAW_SRC)/src/$*.c -o $@
	$(if $(filter decode,$*),$(OBJCOPY) --keep-global-symbol=draw_decode $@)

$(ZLIB_OBJS): $(BUILD)/lib/z/%.o: | $(FETCHED)
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) -w -MMD -MP -c $(ZLIB_SRC)/$*.c -o $@

$(FT_OBJS): $(BUILD)/lib/ft/%.o: | $(FETCHED)
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) -w -DFT2_BUILD_LIBRARY \
		-DFT_CONFIG_MODULES_H='<ftmodule.h>' -DFT_CONFIG_OPTION_SYSTEM_ZLIB \
		-Ideps -I$(FT_SRC)/include -I$(ZLIB_SRC) \
		-MMD -MP -c $(FT_SRC)/src/$*.c -o $@

$(PIXMAN_GEN)/pixman-version.h: deps.mk | $(FETCHED)
	@mkdir -p $(dir $@)
	sed -e 's/@PIXMAN_VERSION_MAJOR@/$(word 1,$(subst ., ,$(PIXMAN_VERSION)))/' \
		-e 's/@PIXMAN_VERSION_MINOR@/$(word 2,$(subst ., ,$(PIXMAN_VERSION)))/' \
		-e 's/@PIXMAN_VERSION_MICRO@/$(word 3,$(subst ., ,$(PIXMAN_VERSION)))/' \
		$(PIXMAN_SRC)/pixman/pixman-version.h.in > $@

$(BUILD)/lib/pixman/pixman-sse2.o: PIXMAN_SIMD = -msse2 -Winline
$(BUILD)/lib/pixman/pixman-ssse3.o: PIXMAN_SIMD = -mssse3 -Winline
$(PIXMAN_OBJS): $(BUILD)/lib/pixman/%.o: | $(FETCHED) \
		$(PIXMAN_GEN)/pixman-version.h
	@mkdir -p $(dir $@)
	$(CC) $(CPPFLAGS) $(CFLAGS) -w $(PIXMAN_SIMD) -DHAVE_CONFIG_H \
		-Ideps/pixman -I$(PIXMAN_GEN) -I$(PIXMAN_SRC)/pixman \
		-MMD -MP -c $(PIXMAN_SRC)/pixman/$*.c -o $@

TERMINUS_PX = 12 14 16 18 20 22 24 28 32
$(GEN)/terminus.gz: deps.mk | $(FETCHED)
	@mkdir -p $(dir $@)
	cat $(foreach p,$(TERMINUS_PX),$(TERMINUS_SRC)/ter-u$(p)n.bdf \
		$(TERMINUS_SRC)/ter-u$(p)b.bdf) | gzip -9n > $@

$(EMBED_OBJ): deps/embed.S $(GEN)/terminus.gz | $(FETCHED)
	@mkdir -p $(dir $@)
	$(CC) -c deps/embed.S -o $@ \
		-DEMBED_TERMINUS='"$(abspath $(GEN))/terminus.gz"' \
		-DEMBED_MONO='"$(abspath $(DEJAVU_SRC))/ttf/DejaVuSansMono.ttf"' \
		-DEMBED_BOLD='"$(abspath $(DEJAVU_SRC))/ttf/DejaVuSansMono-Bold.ttf"' \
		-DEMBED_THEME='"$(abspath $(DRAW_SRC))/data/theme"'

$(SDL_LIB): | $(FETCHED)
	cmake -S $(SDL_SRC) -B $(BUILD)/sdl-build $(SDL_CMAKE) >/dev/null
	cmake --build $(BUILD)/sdl-build --parallel >/dev/null
	cmake --install $(BUILD)/sdl-build >/dev/null

$(DEPS)/tundra-libdraw-$(DRAW_VERSION):
	sh tools/fetch.sh $(DRAW_URL) $(DRAW_SHA256) $@

$(DEPS)/SDL3-$(SDL_VERSION):
	sh tools/fetch.sh $(SDL_URL) $(SDL_SHA256) $@

$(DEPS)/pixman-$(PIXMAN_VERSION):
	sh tools/fetch.sh $(PIXMAN_URL) $(PIXMAN_SHA256) $@

$(DEPS)/freetype-$(FT_VERSION):
	sh tools/fetch.sh $(FT_URL) $(FT_SHA256) $@

$(DEPS)/zlib-$(ZLIB_VERSION):
	sh tools/fetch.sh $(ZLIB_URL) $(ZLIB_SHA256) $@

$(DEPS)/dejavu-$(DEJAVU_VERSION):
	sh tools/fetch.sh $(DEJAVU_URL) $(DEJAVU_SHA256) $@

$(DEPS)/terminus-font-$(TERMINUS_VERSION):
	sh tools/fetch.sh $(TERMINUS_URL) $(TERMINUS_SHA256) $@
endif

$(DEPS)/tundra-libtoa-$(TOA_VERSION):
	sh tools/fetch.sh $(TOA_URL) $(TOA_SHA256) $@

$(DEPS)/tundra-libconf-$(CONF_VERSION):
	sh tools/fetch.sh $(CONF_URL) $(CONF_SHA256) $@

$(DEPS)/wuffs-$(WUFFS_VERSION):
	sh tools/fetch.sh $(WUFFS_URL) $(WUFFS_SHA256) $@

$(DEPS)/wuffs-license-$(WUFFS_VERSION):
	sh tools/fetch.sh $(WUFFS_LICENSE_URL) $(WUFFS_LICENSE_SHA256) $@

-include $(DEPFILES)

$(OBJS): Makefile metapkg $(GEN)/text-ids.h
$(LIB_OBJS): Makefile deps.mk

PORTABLE = OUT=window BUILD=build/portable TARGET=build/portable/tessel \
           TUNDRA_LINK=-static-libgcc

portable:
	$(MAKE) $(PORTABLE)

portable-check:
	$(MAKE) $(PORTABLE) check

WINDOWS = OUT=window CC=$(MINGW)-gcc BUILD=build/windows \
          TARGET=build/windows/tessel.exe TUNDRA_LINK="-static -mwindows -s"
MAKENSIS ?= makensis
DIST = tessel-$(VERSION)-windows-x64
STAGE = $(BUILD)/stage

windows:
	$(MAKE) $(WINDOWS)

windows-dist:
	$(MAKE) $(WINDOWS) dist-windows

define licenses
	mkdir -p $(1)/licenses
	cp LICENSE $(1)/LICENSE.txt
	cp pkg/licenses.txt $(1)/licenses/README.txt
	cp $(SDL_SRC)/LICENSE.txt $(1)/licenses/SDL3.txt
	cp $(PIXMAN_SRC)/COPYING $(1)/licenses/pixman.txt
	cp $(FT_SRC)/docs/FTL.TXT $(1)/licenses/FreeType.txt
	cp $(ZLIB_SRC)/LICENSE $(1)/licenses/zlib.txt
	cp $(WUFFS_LICENSE)/LICENSE $(1)/licenses/wuffs.txt
	cp $(DEJAVU_SRC)/LICENSE $(1)/licenses/DejaVu.txt
	cp $(TERMINUS_SRC)/OFL.TXT $(1)/licenses/Terminus.txt
	cp icons/LICENSE $(1)/licenses/Pixelarticons.txt
endef

LINUX_DIST = tessel-$(VERSION)-linux-x64
LINUX_FILES = pkg/linux/install.sh pkg/linux/tessel.desktop \
              pkg/linux/tessel.xml pkg/linux/tessel.png

linux-dist:
	$(MAKE) $(PORTABLE) dist-linux

dist-linux: $(TARGET) $(WUFFS_LICENSE) LICENSE pkg/licenses.txt $(LINUX_FILES)
	rm -rf $(STAGE) $(BUILD)/$(LINUX_DIST).tar.gz
	mkdir -p $(STAGE)/$(LINUX_DIST)
	$(call licenses,$(STAGE)/$(LINUX_DIST))
	cp $(TARGET) $(STAGE)/$(LINUX_DIST)/tessel
	strip $(STAGE)/$(LINUX_DIST)/tessel
	cp $(LINUX_FILES) $(STAGE)/$(LINUX_DIST)/
	chmod 755 $(STAGE)/$(LINUX_DIST)/install.sh
	tar -C $(STAGE) --owner=0 --group=0 --numeric-owner \
		-czf $(BUILD)/$(LINUX_DIST).tar.gz $(LINUX_DIST)

dist-windows: $(TARGET) $(WUFFS_LICENSE) LICENSE pkg/licenses.txt \
		pkg/windows/tessel.nsi pkg/windows/tessel.ico \
		pkg/windows/header.bmp pkg/windows/side.bmp
	rm -rf $(STAGE) $(BUILD)/$(DIST).zip $(BUILD)/$(DIST)-setup.exe
	$(call licenses,$(STAGE))
	cp $(TARGET) $(STAGE)/tessel.exe
	cd $(STAGE) && zip -qrX9 ../$(DIST).zip .
	$(MAKENSIS) -V2 -DVERSION=$(VERSION) -DVERSION4=$(subst _,.,$(VERSION)).0 \
		-DSTAGE=$$(realpath -m --relative-to=pkg/windows $(STAGE)) \
		-DOUTFILE=$$(realpath -m --relative-to=pkg/windows \
			$(BUILD)/$(DIST)-setup.exe) pkg/windows/tessel.nsi

windows-check-unit:
	$(MAKE) OUT=window CC=$(MINGW)-gcc BUILD=build/windows EXE=.exe \
		UNIT_FLAGS=-g TUNDRA_LINK=-static TEST_RUN="$(WINE)" check-unit

windows-check: windows windows-check-unit
	@TESSEL=build/windows/tessel.exe TESSEL_RUN="$(WINE)" OUT=window \
		sh tests/sys/run.sh

clean:
	rm -rf build $(TARGET)

TEST_BUILD = $(BUILD)/test
UNIT_FLAGS ?= -g -fsanitize=address,undefined -fno-omit-frame-pointer
UNIT_TESTS = $(patsubst tests/unit/%.c,$(TEST_BUILD)/unit/%$(EXE),\
             $(wildcard tests/unit/*.c tests/unit/$(OUT)/*.c))
TEST_RUN ?=

$(TEST_BUILD)/unit/%$(EXE): tests/unit/%.c $(wildcard tests/unit/*.h) \
		$(SRCS) $(HDRS) $(GENS) $(LIB_OBJS) | $(FETCHED) $(SDL_LIB)
	@mkdir -p $(dir $@)
	$(CC) $(TUNDRA_STD) $(CPPFLAGS) $(CFLAGS) $(UNIT_FLAGS) $(TUNDRA_INC) -Itests/unit \
		$(TUNDRA_DEFS) $(TUNDRA_LINK) -o $@ $< $(LIB_OBJS) $(TUNDRA_LIBS)

check-unit: $(UNIT_TESTS)
	@rc=0; for d in src $(wildcard src/$(OUT)); do \
		sh tests/no-text.sh $$d || rc=1; done; \
		for t in $(UNIT_TESTS); do echo "# $$t"; \
		$(TEST_ENV) $(TEST_RUN) $$t || rc=1; done; exit $$rc

check: check-unit $(TARGET)
	@$(TEST_ENV) TESSEL=./$(TARGET) OUT=$(OUT) sh tests/sys/run.sh

FUZZ_CC = clang
FUZZ_TIME = 60
FUZZ_BUILD = $(BUILD)/fuzz
FUZZ_FLAGS = -g -O1 -fno-omit-frame-pointer -fno-sanitize-recover=all \
             -fsanitize=fuzzer,address,undefined

$(FUZZ_BUILD)/fuzz-ase: tests/fuzz/fuzz-ase.c $(SRCS) $(HDRS) $(GENS)
	@mkdir -p $(dir $@)
	$(FUZZ_CC) $(TUNDRA_STD) $(CPPFLAGS) $(FUZZ_FLAGS) $(TUNDRA_INC) \
		$(TUNDRA_DEFS) -o $@ $< $(TUNDRA_LIBS)

$(FUZZ_BUILD)/seed-ase: tests/fuzz/seed-ase.c tests/unit/asefile.h
	@mkdir -p $(dir $@)
	$(CC) $(TUNDRA_STD) $(CPPFLAGS) $(CFLAGS) -Itests/unit -o $@ $< -lz

fuzz: $(FUZZ_BUILD)/fuzz-ase $(FUZZ_BUILD)/seed-ase
	@rm -rf $(FUZZ_BUILD)/corpus && mkdir -p $(FUZZ_BUILD)/corpus
	@$(FUZZ_BUILD)/seed-ase $(FUZZ_BUILD)/corpus
	$(TEST_ENV) $(FUZZ_BUILD)/fuzz-ase -max_total_time=$(FUZZ_TIME) \
		-max_len=8192 -artifact_prefix=$(FUZZ_BUILD)/ $(FUZZ_BUILD)/corpus

.PHONY: all portable portable-check windows windows-check windows-check-unit \
	windows-dist dist-windows linux-dist dist-linux install uninstall clean check check-unit fuzz

PREFIX ?= /usr
DESTDIR ?=

install: $(TARGET)
	install -Dm755 $(TARGET) $(DESTDIR)$(PREFIX)/bin/tessel
	install -Dm644 LICENSE $(DESTDIR)$(PREFIX)/share/licenses/tessel/LICENSE

uninstall:
	rm -f $(DESTDIR)$(PREFIX)/bin/tessel
	rm -rf $(DESTDIR)$(PREFIX)/share/licenses/tessel
