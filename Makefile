CC = gcc
MINGW ?= x86_64-w64-mingw32
WINE ?= wine
VERSION = $(shell grep '^version=' metapkg | cut -d= -f2)

OUT ?= frost
ifeq ($(filter $(OUT),frost window),)
$(error OUT is frost or window)
endif

TUNDRA_STD  = -std=c11
TUNDRA_DEFS = -D_GNU_SOURCE -DTESSEL_VERSION=\"$(VERSION)\"
TUNDRA_DEFS += $(if $(filter window,$(OUT)),-DTESSEL_WINDOW,-DTESSEL_FROST)
TUNDRA_INC  = -Isrc
TUNDRA_LINK =

CFLAGS ?= -Wall -Wextra -O2

BUILD ?= build
TARGET ?= tessel
EXE ?=

SRCS = $(wildcard src/*.c)
HDRS = $(wildcard src/*.h)
OBJS = $(SRCS:src/%.c=$(BUILD)/%.o)
DEPS = $(OBJS:.o=.d)

all: $(TARGET)

$(TARGET): $(OBJS)
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(LDFLAGS) $(TUNDRA_LINK) -o $@ $(OBJS)

$(BUILD)/%.o: src/%.c
	@mkdir -p $(dir $@)
	$(CC) $(TUNDRA_STD) $(CPPFLAGS) $(CFLAGS) $(TUNDRA_INC) $(TUNDRA_DEFS) \
		-MMD -MP -c $< -o $@

-include $(DEPS)

$(OBJS): Makefile metapkg

portable:
	$(MAKE) OUT=window BUILD=build/portable TARGET=build/portable/tessel \
		TUNDRA_LINK=-static-libgcc

windows:
	$(MAKE) OUT=window CC=$(MINGW)-gcc BUILD=build/windows \
		TARGET=build/windows/tessel.exe TUNDRA_LINK=-static

windows-check-unit:
	$(MAKE) OUT=window CC=$(MINGW)-gcc BUILD=build/windows EXE=.exe \
		UNIT_FLAGS=-g TEST_RUN=$(WINE) check-unit

clean:
	rm -rf build $(TARGET)

TEST_BUILD = $(BUILD)/test
UNIT_FLAGS ?= -g -fsanitize=address,undefined -fno-omit-frame-pointer
UNIT_TESTS = $(patsubst tests/unit/%.c,$(TEST_BUILD)/unit/%$(EXE),$(wildcard tests/unit/*.c))
TEST_RUN ?=

$(TEST_BUILD)/unit/%$(EXE): tests/unit/%.c $(wildcard tests/unit/*.h) $(SRCS) $(HDRS)
	@mkdir -p $(dir $@)
	$(CC) $(TUNDRA_STD) $(CFLAGS) $(UNIT_FLAGS) $(TUNDRA_INC) -Itests/unit \
		$(TUNDRA_DEFS) -o $@ $<

check-unit: $(UNIT_TESTS)
	@rc=0; for t in $(UNIT_TESTS); do echo "# $$t"; $(TEST_RUN) $$t || rc=1; done; \
		exit $$rc

check: check-unit $(TARGET)
	@sh tests/sys/run.sh

.PHONY: all portable windows windows-check-unit install uninstall clean check check-unit

PREFIX ?= /usr
DESTDIR ?=

install: $(TARGET)
	install -Dm755 $(TARGET) $(DESTDIR)$(PREFIX)/bin/tessel
	install -Dm644 LICENSE $(DESTDIR)$(PREFIX)/share/licenses/tessel/LICENSE

uninstall:
	rm -f $(DESTDIR)$(PREFIX)/bin/tessel
	rm -rf $(DESTDIR)$(PREFIX)/share/licenses/tessel
