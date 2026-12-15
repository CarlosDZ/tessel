#include <stdlib.h>
#include <string.h>

#include "keys.c"
#include "test.h"
#include "text-langs.c"
#include "text.c"

static struct keymap km;

static int round_trip(const char *spec, const char *want) {
	struct binding b[8];
	char out[128];
	int n = keys_parse(spec, ACT_UNDO, b, 8);

	return n > 0 && keys_format(b, n, out, sizeof(out)) == strlen(want) &&
	       !strcmp(out, want);
}

static int shows(const struct text *t, const char *spec, const char *want) {
	struct binding b;
	char out[128];

	return keys_parse(spec, ACT_UNDO, &b, 1) == 1 &&
	       keys_show(t, &b, out, sizeof(out)) == strlen(want) &&
	       !strcmp(out, want);
}

static void test_spec(void) {
	struct binding b[4];

	CHECK(round_trip("ctrl+z", "ctrl+z") &&
	          round_trip("ctrl+z,  u", "ctrl+z, u") &&
	          round_trip("space l n", "space l n") &&
	          round_trip("ctrl+shift+z", "ctrl+Z") &&
	          round_trip("shift+tab", "shift+tab") &&
	          round_trip("alt+ctrl+f12", "ctrl+alt+f12") &&
	          round_trip("F1", "f1") && round_trip("plus, +", "plus, plus") &&
	          round_trip("comma", "comma") &&
	          round_trip("ctrl++", "ctrl+plus") &&
	          round_trip("\xc3\xb1", "\xc3\xb1") && round_trip("?", "?") &&
	          round_trip("f", "f") && round_trip("ctrl+space", "ctrl+space"),
	      "a key spec reads and writes back in one form");
	CHECK(keys_parse("", ACT_UNDO, b, 4) == 0 &&
	          keys_parse("   ", ACT_UNDO, b, 4) == 0,
	      "an empty spec is no keys");
	CHECK(keys_parse("ctrl+", ACT_UNDO, b, 4) == -2 &&
	          keys_parse("hyper+z", ACT_UNDO, b, 4) == -2 &&
	          keys_parse("ctrl+ctrl+z", ACT_UNDO, b, 4) == -2 &&
	          keys_parse("shift+1", ACT_UNDO, b, 4) == -2 &&
	          keys_parse("shift+space", ACT_UNDO, b, 4) == -2 &&
	          keys_parse("ab", ACT_UNDO, b, 4) == -2 &&
	          keys_parse("f13", ACT_UNDO, b, 4) == -2 &&
	          keys_parse("f01", ACT_UNDO, b, 4) == -2 &&
	          keys_parse("a b c d e", ACT_UNDO, b, 4) == -2 &&
	          keys_parse("a,", ACT_UNDO, b, 4) == -2 &&
	          keys_parse(", a", ACT_UNDO, b, 4) == -2 &&
	          keys_parse("a, b, c", ACT_UNDO, b, 2) == -2 &&
	          keys_parse("\xc3", ACT_UNDO, b, 4) == -2 &&
	          keys_parse("\xe2\x80", ACT_UNDO, b, 4) == -2,
	      "bad specs are refused");
	CHECK(keys_parse("a, b c", ACT_REDO, b, 4) == 2 && b[0].act == ACT_REDO &&
	          b[1].n == 2 && b[1].k[1].code == 'c',
	      "each binding carries its action");
}

static void test_show(void) {
	struct text en, es;

	text_load(&en, 0);
	text_load(&es, text_lang("es"));
	CHECK(shows(&en, "ctrl+z", "Ctrl+Z") &&
	          shows(&en, "ctrl+Z", "Ctrl+Shift+Z") &&
	          shows(&es, "ctrl+Z", "Ctrl+May\xc3\xbas+Z") &&
	          shows(&en, "space l n", "Space l n") &&
	          shows(&es, "space l n", "Espacio l n") && shows(&en, "X", "X") &&
	          shows(&en, "f12", "F12") && shows(&es, "delete", "Supr") &&
	          shows(&en, "plus", "+") && shows(&en, "shift+tab", "Shift+Tab"),
	      "keys show in the language in use");
	text_free(&en);
	text_free(&es);
}

static int feed(struct keyseq *s, const char *keys, int *count) {
	int r = KEYS_NONE;

	for (const char *p = keys; *p; p++) {
		struct key k = {(uint32_t)(unsigned char)*p, 0};

		if (*p == '^') {
			k.code = (uint32_t)(unsigned char)*++p;
			k.mods = KEY_CTRL;
		} else if (*p == '~') {
			k.code = KEY_ESC;
		}
		r = keys_feed(&km, s, k, count);
	}
	return r;
}

static void test_feed(void) {
	struct keyseq s = {0};
	int count = 0;

	keys_default(&km);
	CHECK(feed(&s, "u", &count) == ACT_UNDO && count == 1 && !s.n,
	      "a key runs its action");
	CHECK(feed(&s, "^z", &count) == ACT_UNDO &&
	          feed(&s, "^Z", &count) == ACT_REDO,
	      "with ctrl, and shift makes a capital");
	CHECK(feed(&s, "5l", &count) == ACT_RIGHT && count == 5 &&
	          feed(&s, "120j", &count) == ACT_DOWN && count == 120,
	      "a count goes before the key");
	CHECK(feed(&s, "99999h", &count) == ACT_LEFT && count == KEYS_COUNT_MAX,
	      "and has a top");
	CHECK(feed(&s, " ", &count) == KEYS_PENDING &&
	          feed(&s, "l", &count) == KEYS_PENDING && s.n == 2 &&
	          feed(&s, "n", &count) == ACT_LAYER_NEW && !s.n,
	      "the leader waits for the rest of the keys");
	CHECK(feed(&s, " lz", &count) == KEYS_NONE && !s.n &&
	          feed(&s, "h", &count) == ACT_LEFT,
	      "a wrong sequence is dropped");
	CHECK(feed(&s, "3 ~", &count) == KEYS_NONE && !s.n && !s.count &&
	          feed(&s, "~", &count) == ACT_PEN_UP,
	      "Esc drops what was waiting, and alone it lifts the pen");
	CHECK(feed(&s, "0", &count) == KEYS_NONE &&
	          feed(&s, "10k", &count) == ACT_UP && count == 10,
	      "0 only counts after another digit");
}

static void test_set(void) {
	struct binding b[4];
	int clash, n;

	keys_default(&km);
	n = keys_parse("space l", ACT_UNDO, b, 4);
	CHECK(keys_set(&km, ACT_UNDO, b, n, &clash) == -2 && clash == ACT_LAYER_NEW,
	      "a key that starts another one is refused, naming it");
	n = keys_parse("h", ACT_UNDO, b, 4);
	CHECK(keys_set(&km, ACT_UNDO, b, n, &clash) == -2 && clash == ACT_LEFT,
	      "so is one in use");
	n = keys_parse("q, q w", ACT_UNDO, b, 4);
	CHECK(keys_set(&km, ACT_UNDO, b, n, &clash) == -2 && clash == ACT_UNDO,
	      "and two that clash with each other");
	n = keys_parse("ctrl+u, q", ACT_UNDO, b, 4);
	CHECK(keys_set(&km, ACT_UNDO, b, n, &clash) == 0 &&
	          keys_of(&km, ACT_UNDO, b, 4) == 2 && b[0].k[0].code == 'u' &&
	          b[1].k[0].code == 'q',
	      "the keys of an action are replaced");
	n = keys_parse("u", ACT_REDO, b, 4);
	CHECK(keys_set(&km, ACT_REDO, b, n, &clash) == 0 &&
	          keys_of(&km, ACT_REDO, b, 4) == 1,
	      "a freed key can be taken");
	CHECK(keys_set(&km, ACT_KEYS, b, 0, &clash) == 0 &&
	          keys_of(&km, ACT_KEYS, b, 4) == 0,
	      "an action can have no keys");
}

static void test_defaults(void) {
	int ok = 1;

	keys_default(&km);
	for (int i = 0; i < km.n; i++)
		for (int j = 0; j < km.n; j++)
			if (i != j && keys_prefix(&km.b[i], &km.b[j]))
				ok = 0;
	CHECK(ok, "no default key starts another one");
}

int main(void) {
	test_spec();
	test_show();
	test_feed();
	test_set();
	test_defaults();
	return test_summary();
}
