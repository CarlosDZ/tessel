#ifndef TESSEL_KEYS_H
#define TESSEL_KEYS_H

#include <stddef.h>
#include <stdint.h>

#include "text.h"

#define KEY_CTRL 1u
#define KEY_ALT 2u
#define KEY_SHIFT 4u

enum key_code {
	KEY_ESC = 0x110000,
	KEY_ENTER,
	KEY_TAB,
	KEY_BACKSPACE,
	KEY_DELETE,
	KEY_INSERT,
	KEY_HOME,
	KEY_END,
	KEY_PGUP,
	KEY_PGDN,
	KEY_UP,
	KEY_DOWN,
	KEY_LEFT,
	KEY_RIGHT,
	KEY_F1,
	KEY_F12 = KEY_F1 + 11,
};

#define KEYS_SEQ 4
#define KEYS_MAX 256
#define KEYS_COUNT_MAX 9999
#define KEYS_PENDING (-1)
#define KEYS_NONE (-2)

struct key {
	uint32_t code;
	unsigned mods;
};

struct binding {
	int act;
	int n;
	struct key k[KEYS_SEQ];
};

struct keymap {
	int n;
	struct binding b[KEYS_MAX];
};

struct keyseq {
	int n;
	struct key k[KEYS_SEQ];
	int count;
};

void keys_default(struct keymap *m);
int keys_parse(const char *spec, int act, struct binding *out, int max);
size_t keys_format(const struct binding *b, int n, char *out, size_t len);
size_t keys_show(const struct text *t, const struct binding *b, char *out,
                 size_t len);
int keys_of(const struct keymap *m, int act, struct binding *out, int max);
int keys_set(struct keymap *m, int act, const struct binding *b, int n,
             int *clash);
int keys_feed(const struct keymap *m, struct keyseq *s, struct key k,
              int *count);

#endif
