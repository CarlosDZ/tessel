#include <stdlib.h>
#include <string.h>

#include "icon-art.c"
#include "icons.c"
#include "test.h"

static struct icons ic;

static int ink(int icon) {
	int n = 0;

	for (int i = 0; i < ICON_PX * ICON_PX; i++)
		n += ic.mask[icon][i];
	return n;
}

static void test_builtin(void) {
	int all = 1, named = 1, acts = 1;

	CHECK(icons_init(&ic) == 0, "every icon compiles from its source");
	for (int i = 0; i < ICON_COUNT; i++) {
		all &= ink(i) > 0 && ink(i) < ICON_PX * ICON_PX;
		for (int k = i + 1; k < ICON_COUNT; k++)
			named &= strcmp(icon_name(i), icon_name(k)) < 0;
	}
	CHECK(all, "and has ink, but not everywhere");
	CHECK(named && icon_nsrcs == ICON_COUNT,
	      "one source per icon, in the order of their names");
	for (int a = 0; a < ACT_COUNT; a++)
		acts &= icon_act(a) >= 0 && icon_act(a) < ICON_COUNT;
	for (int g = 0; g < TG_COUNT; g++)
		acts &= icon_group(g) >= 0 && icon_group(g) < ICON_COUNT;
	CHECK(acts, "every action and tool group has an icon");
	CHECK(icon_act(ACT_UNDO) == ICON_UNDO && icon_group(TG_FILL) == ICON_FILL,
	      "undo and fill have their own");
}

static void test_user(void) {
	static const char dot[] = "size = 8 8\n"
	                          "palette {\n"
	                          ". = clear\n"
	                          "x = ff0000\n"
	                          "}\n"
	                          "base {\n"
	                          "row = ........\n"
	                          "row = ........\n"
	                          "row = ........\n"
	                          "row = ...xx...\n"
	                          "row = ...xx...\n"
	                          "row = ........\n"
	                          "row = ........\n"
	                          "row = ........\n"
	                          "}\n";
	uint8_t keep[ICON_PX * ICON_PX];
	void *toa = NULL;
	size_t n = 0;
	char err[TTOA_ERR_MAX];

	memcpy(keep, ic.mask[ICON_SAVE], sizeof(keep));
	CHECK(icons_set(&ic, ICON_SAVE, "nonsense", 8) == -2 &&
	          !memcmp(keep, ic.mask[ICON_SAVE], sizeof(keep)),
	      "a file that is not a drawing keeps the icon");
	CHECK(icons_set(&ic, ICON_SAVE, dot, strlen(dot)) == 0 &&
	          ink(ICON_SAVE) == 4 && ic.mask[ICON_SAVE][11 * ICON_PX + 11] &&
	          ic.mask[ICON_SAVE][12 * ICON_PX + 12],
	      "a source of another size goes in the middle");
	CHECK(ttoa_compile(dot, strlen(dot), icons_no_png, NULL, &toa, &n, err) ==
	              0 &&
	          icons_set(&ic, ICON_OPEN, toa, n) == 0 && ink(ICON_OPEN) == 4,
	      "and so does a drawing");
	free(toa);
}

static void test_scale(void) {
	static uint8_t m[48 * 48];
	int same = 1, half = 0, full = 0;

	icons_init(&ic);
	CHECK(icons_px(24) == 24 && icons_px(40) == 24 && icons_px(48) == 48 &&
	          icons_px(16) == 12 && icons_px(5) == 5 &&
	          icons_px(1000) == ICON_SCALED_MAX,
	      "icons grow in whole steps, and halve below their size");
	icons_scale(&ic, ICON_PENCIL, 48, m);
	for (int y = 0; y < 48; y++)
		for (int x = 0; x < 48; x++)
			same &= m[y * 48 + x] == ic.mask[ICON_PENCIL][y / 2 * 24 + x / 2];
	CHECK(same, "twice as big, each pixel is a square of four");
	icons_scale(&ic, ICON_SQUARE, 12, m);
	for (int i = 0; i < 12 * 12; i++)
		half += m[i];
	full = ink(ICON_SQUARE);
	CHECK(half > 0 && half * 4 <= full + 8 && half * 4 >= full - 8,
	      "at half size a two pixel stroke keeps its shape");
}

int main(void) {
	test_builtin();
	test_user();
	test_scale();
	return test_summary();
}
