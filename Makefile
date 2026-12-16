CC = gcc
MINGW ?= x86_64-w64-mingw32
WINE ?= wine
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
TUNDRA_LIBS = -ltundra-toa -ltundra-conf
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
FETCHED = $(filter $(DEPS)/%,$(TOA_SRC) $(CONF_SRC) $(WUFFS_SRC))
TUNDRA_INC += -I$(TOA_SRC)/include -I$(CONF_SRC)/include
LIB_INC  = -I$(TOA_SRC)/include -I$(TOA_SRC)/src -I$(CONF_SRC)/include \
           -isystem $(WUFFS_SRC)
LIB_DEFS = -D_GNU_SOURCE -DTTOA_VERSION=\"$(TOA_VERSION)\" \
           -DTCONF_VERSION=\"$(CONF_VERSION)\"
TOA_OBJS = $(patsubst %,$(BUILD)/lib/toa/%.o,compile frame png toa toap version)
CONF_OBJS = $(BUILD)/lib/conf/parse.o
LIB_OBJS = $(TOA_OBJS) $(CONF_OBJS)
endif

SRCS = $(wildcard src/*.c src/$(OUT)/*.c)
HDRS = $(wildcard src/*.h src/$(OUT)/*.h)
GEN = $(BUILD)/gen
LANGS = lang/en $(filter-out lang/en,$(sort $(wildcard lang/*)))
GENS = $(GEN)/text-ids.h $(GEN)/text-langs.c
OBJS = $(SRCS:src/%.c=$(BUILD)/%.o) $(GEN)/text-langs.o
DEPFILES = $(OBJS:.o=.d) $(LIB_OBJS:.o=.d)

all: $(TARGET)

$(TARGET): $(OBJS) $(LIB_OBJS)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(LDFLAGS) $(TUNDRA_LINK) -o $@ $(OBJS) $(LIB_OBJS) \
		$(TUNDRA_LIBS)

$(BUILD)/%.o: src/%.c | $(FETCHED)
	@mkdir -p $(dir $@)
	$(CC) $(TUNDRA_STD) $(CPPFLAGS) $(CFLAGS) $(TUNDRA_INC) $(TUNDRA_DEFS) \
		-MMD -MP -c $< -o $@

$(GEN)/text-langs.o: $(GEN)/text-langs.c
	$(CC) $(TUNDRA_STD) $(CPPFLAGS) $(CFLAGS) $(TUNDRA_INC) $(TUNDRA_DEFS) \
		-c $< -o $@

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

$(CONF_OBJS): $(BUILD)/lib/conf/%.o: | $(FETCHED)
	@mkdir -p $(dir $@)
	$(CC) $(TUNDRA_STD) $(CPPFLAGS) $(CFLAGS) $(LIB_INC) $(LIB_DEFS) \
		-MMD -MP -c $(CONF_SRC)/src/$*.c -o $@

$(DEPS)/tundra-libtoa-$(TOA_VERSION):
	sh tools/fetch.sh $(TOA_URL) $(TOA_SHA256) $@

$(DEPS)/tundra-libconf-$(CONF_VERSION):
	sh tools/fetch.sh $(CONF_URL) $(CONF_SHA256) $@

$(DEPS)/wuffs-$(WUFFS_VERSION):
	sh tools/fetch.sh $(WUFFS_URL) $(WUFFS_SHA256) $@

-include $(DEPFILES)

$(OBJS): Makefile metapkg $(GEN)/text-ids.h
$(LIB_OBJS): Makefile deps.mk

PORTABLE = OUT=window BUILD=build/portable TARGET=build/portable/tessel \
           TUNDRA_LINK=-static-libgcc

portable:
	$(MAKE) $(PORTABLE)

portable-check:
	$(MAKE) $(PORTABLE) check

windows:
	$(MAKE) OUT=window CC=$(MINGW)-gcc BUILD=build/windows \
		TARGET=build/windows/tessel.exe TUNDRA_LINK=-static

windows-check-unit:
	$(MAKE) OUT=window CC=$(MINGW)-gcc BUILD=build/windows EXE=.exe \
		UNIT_FLAGS=-g TUNDRA_LINK=-static TEST_RUN=$(WINE) check-unit

clean:
	rm -rf build $(TARGET)

TEST_BUILD = $(BUILD)/test
UNIT_FLAGS ?= -g -fsanitize=address,undefined -fno-omit-frame-pointer
UNIT_TESTS = $(patsubst tests/unit/%.c,$(TEST_BUILD)/unit/%$(EXE),\
             $(wildcard tests/unit/*.c tests/unit/$(OUT)/*.c))
TEST_RUN ?=

$(TEST_BUILD)/unit/%$(EXE): tests/unit/%.c $(wildcard tests/unit/*.h) \
		$(SRCS) $(HDRS) $(GENS) $(LIB_OBJS) | $(FETCHED)
	@mkdir -p $(dir $@)
	$(CC) $(TUNDRA_STD) $(CFLAGS) $(UNIT_FLAGS) $(TUNDRA_INC) -Itests/unit \
		$(TUNDRA_DEFS) $(TUNDRA_LINK) -o $@ $< $(LIB_OBJS) $(TUNDRA_LIBS)

check-unit: $(UNIT_TESTS)
	@rc=0; for d in src $(wildcard src/$(OUT)); do \
		sh tests/no-text.sh $$d || rc=1; done; \
		for t in $(UNIT_TESTS); do echo "# $$t"; \
		$(TEST_ENV) $(TEST_RUN) $$t || rc=1; done; exit $$rc

check: check-unit $(TARGET)
	@$(TEST_ENV) TESSEL=./$(TARGET) OUT=$(OUT) sh tests/sys/run.sh

.PHONY: all portable portable-check windows windows-check-unit install \
	uninstall clean check check-unit

PREFIX ?= /usr
DESTDIR ?=

install: $(TARGET)
	install -Dm755 $(TARGET) $(DESTDIR)$(PREFIX)/bin/tessel
	install -Dm644 LICENSE $(DESTDIR)$(PREFIX)/share/licenses/tessel/LICENSE

uninstall:
	rm -f $(DESTDIR)$(PREFIX)/bin/tessel
	rm -rf $(DESTDIR)$(PREFIX)/share/licenses/tessel
