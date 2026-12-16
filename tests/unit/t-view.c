#include <stdlib.h>
#include <string.h>

#include "anim.c"
#include "doc.c"
#include "test.h"
#include "theme.c"
#include "tile.c"
#include "undo.c"
#include "view.c"

static struct doc_color pal4[4] = {
    {{TTOA_FIXED, 0, 0, 0, 0, 0, 0}, ""},
    {{TTOA_FIXED, 255, 255, 0, 0, 0, 0}, ""},
    {{TTOA_TERMINAL, 255, 0, 255, 0, 0, 4}, ""},
    {{TTOA_NAMED, 255, 0, 0, 255, 0, 0}, "accent"},
};

static void put(struct doc *d, int f, int x, int y, int v) {
	doc_begin(d);
	doc_put(d, f, 0, x, y, v);
	doc_end(d);
	doc_flush(d);
}

static long covered(const struct view *v) {
	long n = 0;

	for (int i = 0; i < v->nzone; i++)
		n += (long)v->zone[i].w * v->zone[i].h;
	return n;
}

static int same_pixels(const struct view *v, const struct doc *d, int f) {
	for (int y = 0; y < d->h; y++)
		for (int x = 0; x < d->w; x++)
			if (v->px[y * d->w + x] != doc_pixel(d, f, x, y))
				return 0;
	return 1;
}

static int dirty_count(const struct view *v) {
	int n = 0;

	for (int i = 0; i < TTOAP_PALETTE_MAX; i++)
		n += view_pal_changed(v, i);
	return n;
}

static void test_first(void) {
	struct doc *d;
	struct view v;

	doc_new(&d, 20, 12, pal4, 4, "a");
	view_init(&v);
	CHECK(view_update(&v, d, 0, NULL) == 0 && v.fresh && v.w == 20 && v.h == 12,
	      "the first update makes the picture");
	CHECK(v.nzone == 0, "a blank drawing sends no zone");
	CHECK(dirty_count(&v) == 3 && !view_pal_changed(&v, 0) &&
	          view_pal_changed(&v, 3),
	      "the first update sends the colors that are not transparent");
	v.fresh = 0;
	CHECK(view_update(&v, d, 0, NULL) == 0 && !v.fresh && v.nzone == 0 &&
	          dirty_count(&v) == 0,
	      "with no change nothing is sent");
	view_free(&v);
	doc_free(d);
}

static void test_stroke(void) {
	struct doc *d;
	struct view v;
	int ok = 1;

	doc_new(&d, 2048, 2048, pal4, 4, "a");
	view_init(&v);
	view_update(&v, d, 0, NULL);
	v.fresh = 0;
	put(d, 0, 1000, 1500, 2);
	view_update(&v, d, 0, NULL);
	CHECK(v.nzone == 1 && v.zone[0].x == 1000 && v.zone[0].y == 1500 &&
	          v.zone[0].w == 1 && v.zone[0].h == 1,
	      "a stroke on a big drawing sends only its zone");
	CHECK(v.px[1500 * 2048 + 1000] == 2, "the view keeps what it sent");
	CHECK(dirty_count(&v) == 0, "a stroke sends no color");

	doc_begin(d);
	for (int x = 5; x < 30; x++)
		doc_put(d, 0, 0, x, 9, 1);
	doc_end(d);
	doc_flush(d);
	view_update(&v, d, 0, NULL);
	CHECK(v.nzone == 1 && v.zone[0].x == 5 && v.zone[0].w == 25 &&
	          v.zone[0].y == 9 && v.zone[0].h == 1,
	      "a line across tiles goes in one zone");

	doc_begin(d);
	doc_put(d, 0, 0, 3, 3, 1);
	doc_put(d, 0, 0, 900, 3, 1);
	doc_end(d);
	doc_flush(d);
	view_update(&v, d, 0, NULL);
	CHECK(v.nzone == 2 && covered(&v) == 2,
	      "two far points go in two small zones");
	doc_undo(d);
	doc_flush(d);
	view_update(&v, d, 0, NULL);
	CHECK(v.nzone == 2 && covered(&v) == 2, "an undo sends the same zones");
	for (int i = 0; i < v.nzone; i++)
		ok &= v.px[v.zone[i].y * 2048 + v.zone[i].x] == 0;
	CHECK(ok, "an undo clears them");
	view_free(&v);
	doc_free(d);
}

static void test_upload(void) {
	struct doc *d;
	struct view v;
	int ok = 1;

	doc_new(&d, 300, 270, pal4, 4, "a");
	doc_begin(d);
	for (int y = 0; y < 270; y++)
		for (int x = 0; x < 300; x++)
			doc_put(d, 0, 0, x, y, 1 + (x + y) % 3);
	doc_end(d);
	doc_flush(d);
	view_init(&v);
	view_update(&v, d, 0, NULL);
	CHECK(covered(&v) == 300 * 270, "a full drawing covers each pixel once");
	for (int i = 0; i < v.nzone; i++)
		ok &= (long)v.zone[i].w * v.zone[i].h <= VIEW_ZONE_PX;
	CHECK(ok && v.nzone < 10, "a full drawing goes in a few large zones");
	CHECK(same_pixels(&v, d, 0), "the view holds the drawing");
	view_free(&v);
	doc_free(d);
}

static void test_frames(void) {
	struct doc *d;
	struct view v;
	struct doc_color c = {{TTOA_FIXED, 255, 9, 9, 9, 0, 0}, ""};
	int f;

	doc_new(&d, 64, 64, pal4, 4, "a");
	put(d, 0, 10, 10, 1);
	doc_anim_add(d, 0, "walk");
	f = d->anims[0].first;
	put(d, f, 40, 50, 2);
	view_init(&v);
	view_update(&v, d, 0, NULL);
	v.fresh = 0;
	view_update(&v, d, f, NULL);
	CHECK(v.nzone == 1 && v.zone[0].x == 40 && v.zone[0].y == 50 &&
	          covered(&v) == 1 && same_pixels(&v, d, f),
	      "another frame sends only what differs");
	doc_frame_color(d, f, 1, &c);
	view_update(&v, d, f, NULL);
	CHECK(v.nzone == 0 && dirty_count(&v) == 1 && view_pal_changed(&v, 1) &&
	          v.pal[1].c.r == 9,
	      "a color of the frame sends only that color");
	view_update(&v, d, 0, NULL);
	CHECK(dirty_count(&v) == 1 && v.pal[1].c.r == 255 && v.nzone == 1,
	      "back at the base, its color and its pixels");
	view_free(&v);
	doc_free(d);
}

static void test_theme(void) {
	static const char text[] = "accent = 102030\ncolor4 = 405060 128\n";
	struct theme *t = theme_new();
	struct doc *d;
	struct view v;

	theme_parse(t, text, sizeof(text) - 1);
	doc_new(&d, 8, 8, pal4, 4, "a");
	view_init(&v);
	view_update(&v, d, 0, NULL);
	CHECK(v.pal[3].c.kind == TTOA_NAMED && !strcmp(v.pal[3].name, "accent"),
	      "a theme color keeps its name");
	view_update(&v, d, 0, t);
	CHECK(dirty_count(&v) == 2 && v.pal[3].c.kind == TTOA_FIXED &&
	          v.pal[3].c.r == 0x10 && v.pal[3].c.b == 0x30 &&
	          v.pal[2].c.kind == TTOA_FIXED && v.pal[2].c.g == 0x50 &&
	          v.pal[2].c.alpha == 128,
	      "with another theme the colors go resolved");
	view_update(&v, d, 0, NULL);
	CHECK(dirty_count(&v) == 2 && v.pal[3].c.kind == TTOA_NAMED,
	      "back to the theme in use");
	view_free(&v);
	doc_free(d);
	free(t);
}

static void test_resize(void) {
	struct doc *d, *e;
	struct view v;

	doc_new(&d, 16, 16, pal4, 4, "a");
	doc_new(&e, 24, 8, pal4, 4, "a");
	put(e, 0, 23, 7, 1);
	view_init(&v);
	view_update(&v, d, 0, NULL);
	v.fresh = 0;
	view_update(&v, e, 0, NULL);
	CHECK(v.fresh && v.w == 24 && v.h == 8 && v.nzone == 1 &&
	          v.zone[0].x == 23 && v.zone[0].y == 7,
	      "another size makes the picture anew");
	view_reset(&v);
	view_update(&v, e, 0, NULL);
	CHECK(v.fresh && v.nzone == 1 && dirty_count(&v) == 3,
	      "a reset sends everything again");
	view_free(&v);
	doc_free(d);
	doc_free(e);
}

int main(void) {
	test_first();
	test_stroke();
	test_upload();
	test_frames();
	test_theme();
	test_resize();
	return test_summary();
}
