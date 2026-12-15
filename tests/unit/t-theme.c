#include <stdlib.h>
#include <string.h>

#include "anim.c"
#include "doc.c"
#include "test.h"
#include "theme.c"
#include "tile.c"
#include "undo.c"

static const char dark[] = "color0 = 1f2529\n"
                           "color1 = ff1712\n"
                           "color12 = a0c6ff\n"
                           "background = 0f1417\n"
                           "accent = 66dc5c\n"
                           "shadow = 000000 128\n"
                           "borealis.fallen = 4d2623\n";

static const char light[] = "color1 = c00000\n"
                            "accent = 008000 64\n";

static struct theme *load(const char *text) {
	struct theme *t = theme_new();

	if (!t || theme_parse(t, text, strlen(text)) < 0)
		abort();
	return t;
}

static int bad(const char *text, int err, int line) {
	struct theme *t = theme_new();
	int ok = theme_parse(t, text, strlen(text)) == -2 && t->err == err &&
	         t->err_line == line && t->n == 0;

	free(t);
	return ok;
}

static struct doc_color color(int kind, int ref, const char *name, int alpha,
                              uint32_t rgb) {
	struct doc_color c = {{(uint8_t)kind, (uint8_t)alpha, (uint8_t)(rgb >> 16),
	                       (uint8_t)(rgb >> 8), (uint8_t)rgb, 0, (uint16_t)ref},
	                      ""};

	snprintf(c.name, sizeof(c.name), "%s", name);
	return c;
}

static void test_parse(void) {
	struct theme *t = load(dark);

	CHECK(t->n == 7 && theme_get(t, "color1", 0) == 0xffff1712 &&
	          theme_get(t, "shadow", 0) == 0x80000000 &&
	          theme_get(t, "nothing", 7) == 7 &&
	          theme_get(t, "borealis.fallen", 0) == 0xff4d2623,
	      "a theme gives its colors, with alpha");
	CHECK(theme_parse(t, light, strlen(light)) == 0 && t->n == 7 &&
	          theme_get(t, "color1", 0) == 0xffc00000 &&
	          theme_get(t, "accent", 0) == 0x40008000 &&
	          theme_get(t, "color0", 0) == 0xff1f2529,
	      "a second file replaces only its own colors");
	CHECK(theme_get(NULL, "color1", 9) == 9 &&
	          theme_get(t, "a.name.longer.than.thirty.one.bytes", 9) == 9,
	      "no theme or a long name gives the fallback");
	CHECK(theme_parse(t, "bad = 12", 8) == -2 && t->err == THEME_COLOR &&
	          theme_get(t, "color1", 0) == 0xffc00000,
	      "a bad file leaves the theme as it was");
	free(t);
	CHECK(bad("color1 = ff0000\nx {\n}\n", THEME_BLOCK, 2) &&
	          bad("a = 00000g\n", THEME_COLOR, 1) &&
	          bad("a = 000000 256\n", THEME_COLOR, 1) &&
	          bad("a = 000000 1x\n", THEME_COLOR, 1) &&
	          bad("a = 0000001\n", THEME_COLOR, 1) &&
	          bad("a = 000000\nb = 111111\na = 222222\n", THEME_TWICE, 3) &&
	          bad("a = \"\n", THEME_SYNTAX, 1),
	      "bad files say what and where");
}

static void test_resolve(void) {
	struct theme *t = load(dark), *other = load(dark);
	struct doc_color fixed = color(TTOA_FIXED, 0, "", 255, 0x102030),
	                 term = color(TTOA_TERMINAL, 1, "", 255, 0x010101),
	                 half = color(TTOA_TERMINAL, 12, "", 128, 0x010101),
	                 named = color(TTOA_NAMED, 0, "accent", 255, 0x020202),
	                 shadow = color(TTOA_NAMED, 0, "shadow", 128, 0),
	                 lost = color(TTOA_NAMED, 0, "gone", 255, 0x030303);

	theme_parse(other, light, strlen(light));
	CHECK(theme_resolve(t, &fixed) == 0xff102030 &&
	          theme_resolve(t, &term) == 0xffff1712 &&
	          theme_resolve(t, &half) == 0x80a0c6ff &&
	          theme_resolve(t, &named) == 0xff66dc5c &&
	          theme_resolve(t, &shadow) == 0x40000000 &&
	          theme_resolve(t, &lost) == 0xff030303,
	      "a palette color resolves like libdraw does it");
	CHECK(theme_resolve(other, &fixed) == 0xff102030 &&
	          theme_resolve(other, &term) == 0xffc00000 &&
	          theme_resolve(other, &named) == 0x40008000,
	      "with another theme only the theme colors change");
	CHECK(theme_resolve(NULL, &term) == 0xff010101,
	      "with no theme a theme color shows its own color");
	free(t);
	free(other);
}

static void test_palette(void) {
	struct theme *t = load(dark), *other = load(dark);
	struct doc_color pal[3] = {color(TTOA_FIXED, 0, "", 0, 0),
	                           color(TTOA_TERMINAL, 1, "", 255, 0x010101),
	                           color(TTOA_FIXED, 0, "", 255, 0x0000ff)};
	struct doc_color named = color(TTOA_NAMED, 0, "accent", 255, 0);
	uint32_t argb[3];
	struct doc *d;

	theme_parse(other, light, strlen(light));
	if (doc_new(&d, 8, 8, pal, 3, "Line") < 0)
		abort();
	doc_anim_add(d, 0, "a");
	doc_frame_color(d, 1, 2, &named);
	theme_palette(t, d, 0, argb);
	CHECK(argb[0] == 0 && argb[1] == 0xffff1712 && argb[2] == 0xff0000ff,
	      "the palette of the base");
	theme_palette(t, d, 1, argb);
	CHECK(argb[1] == 0xffff1712 && argb[2] == 0xff66dc5c,
	      "a frame resolves its own colors too");
	theme_palette(other, d, 1, argb);
	CHECK(argb[1] == 0xffc00000 && argb[2] == 0x40008000,
	      "and with another theme");
	doc_free(d);
	free(t);
	free(other);
}

static void test_pick(void) {
	struct theme *t = load("accent = 66dc5c\n"
	                       "color12 = a0c6ff\n"
	                       "tessel.canvas = 202020\n"
	                       "color3 = d2a408\n"
	                       "color16 = 010101\n"
	                       "color03 = 020202\n"
	                       "shadow = 000000 128\n");
	int idx[THEME_MAX], n = theme_picks(t, idx, THEME_MAX);
	struct doc_color c;

	CHECK(n == 6 && !strcmp(t->c[idx[0]].name, "color3") &&
	          !strcmp(t->c[idx[1]].name, "color12") &&
	          !strcmp(t->c[idx[2]].name, "accent") &&
	          !strcmp(t->c[idx[3]].name, "color16") &&
	          !strcmp(t->c[idx[4]].name, "color03") &&
	          !strcmp(t->c[idx[5]].name, "shadow"),
	      "the picker lists terminal colors first, then the named ones, "
	      "without those of one program");
	theme_pick(t, idx[1], &c);
	CHECK(c.c.kind == TTOA_TERMINAL && c.c.ref == 12 && c.c.alpha == 255 &&
	          c.c.r == 0xa0 && c.c.g == 0xc6 && c.c.b == 0xff &&
	          doc_color_ok(&c),
	      "a terminal color keeps the color of the theme as its own");
	theme_pick(t, idx[5], &c);
	CHECK(c.c.kind == TTOA_NAMED && !strcmp(c.name, "shadow") &&
	          c.c.alpha == 255 && c.c.r == 0 && doc_color_ok(&c) &&
	          theme_resolve(t, &c) == 0x80000000,
	      "a named color too, and the alpha comes from the theme");
	CHECK(theme_picks(t, idx, 2) == 2, "the list stops at the room given");
	free(t);
}

int main(void) {
	test_parse();
	test_resolve();
	test_palette();
	test_pick();
	return test_summary();
}
