#include <stdlib.h>
#include <string.h>

#include "anim.c"
#include "ase.c"
#include "decode.c"
#include "doc.c"
#include "export.c"
#include "gif.c"
#include "import.c"
#include "png.c"
#include "project.c"
#include "test.h"
#include "text-langs.c"
#include "text.c"
#include "theme.c"
#include "tile.c"
#include "undo.c"

#define RED 0xffe01010u
#define GREEN 0xff10e010u
#define GLASS 0x804060ffu

static void *encode(int w, int h, const uint32_t *pal, int npal,
                    const uint8_t *idx, const uint32_t *argb, size_t *len) {
	struct png p;
	void *out = NULL;

	if (png_begin(&p, w, h, pal, npal, 0, 0) < 0 ||
	    png_frame(&p, idx, argb, 0) < 0 || png_end(&p, &out, len) < 0)
		abort();
	png_free(&p);
	return out;
}

static int load(const void *buf, size_t len, struct image *im) {
	char err[DECODE_ERR];

	return decode_image(buf, len, im, err);
}

static uint32_t color_of(const struct doc *d, int v) {
	const struct ttoa_color *c = &d->pal[v].c;

	return v == 0 ? 0
	              : (uint32_t)c->alpha << 24 | (uint32_t)c->r << 16 |
	                    (uint32_t)c->g << 8 | c->b;
}

static void test_indexed(void) {
	static const uint32_t pal[4] = {RED, 0, GREEN, GLASS};
	static const uint8_t idx[6] = {1, 0, 2, 3, 3, 1};
	struct image im;
	struct doc *d;
	size_t len;
	void *buf = encode(3, 2, pal, 4, idx, NULL, &len);
	int why;

	CHECK(load(buf, len, &im) == 0 && im.idx && im.npal == 4 && im.w == 3 &&
	          im.pal[3] == GLASS,
	      "an indexed png keeps its palette");
	CHECK(import_image(&im, 3, 2, "Line", "cat", &d, &why) == 0 &&
	          d->npal == 4 && color_of(d, 1) == RED &&
	          color_of(d, 2) == GREEN && color_of(d, 3) == GLASS,
	      "in its order, with the clear one first and the alpha kept");
	CHECK(doc_pixel(d, 0, 0, 0) == 0 && doc_pixel(d, 0, 1, 0) == 1 &&
	          doc_pixel(d, 0, 2, 0) == 2 && doc_pixel(d, 0, 0, 1) == 3 &&
	          d->nframes == 1 && d->nanims == 0 && d->hist.n == 0,
	      "one cell is the base, with nothing to undo");
	doc_free(d);
	image_free(&im);
	free(buf);
}

static void test_true_color(void) {
	uint32_t argb[300];
	struct image im;
	struct doc *d;
	size_t len;
	void *buf;
	int why;

	for (int i = 0; i < 6; i++)
		argb[i] = (uint32_t[]){GREEN, 0x00ffffffu, RED, GREEN, GLASS, 0}[i];
	buf = encode(3, 2, NULL, 0, NULL, argb, &len);
	CHECK(load(buf, len, &im) == 0 && im.argb && !im.idx,
	      "a true color png comes as colors");
	CHECK(import_image(&im, 3, 2, "Line", "cat", &d, &why) == 0 &&
	          d->npal == 4 && color_of(d, 1) == GREEN &&
	          color_of(d, 2) == RED && color_of(d, 3) == GLASS &&
	          doc_pixel(d, 0, 1, 0) == 0,
	      "the colors go in the order they appear, and any clear is clear");
	doc_free(d);
	image_free(&im);
	free(buf);
	for (int i = 0; i < 300; i++)
		argb[i] = 0xff000000u | (uint32_t)i * 4099u;
	buf = encode(30, 10, NULL, 0, NULL, argb, &len);
	CHECK(load(buf, len, &im) == 0 &&
	          import_image(&im, 30, 10, "Line", "cat", &d, &why) == -2 &&
	          why == IMPORT_COLORS && !d,
	      "more than 255 colors are refused");
	image_free(&im);
	free(buf);
}

static void test_sheet(void) {
	uint8_t idx[16 * 8];
	static const uint32_t pal[3] = {0, RED, GREEN};
	struct image im;
	struct doc *d;
	size_t len;
	void *buf;
	int why;

	memset(idx, 0, sizeof(idx));
	idx[0] = 1;
	idx[4 + 1] = 2;
	idx[8 + 2] = 1;
	idx[4 * 16 + 2] = 1;
	buf = encode(16, 8, pal, 3, idx, NULL, &len);
	load(buf, len, &im);
	CHECK(import_image(&im, 4, 4, "Line", "walk", &d, &why) == 0 && d->w == 4 &&
	          d->h == 4 && d->nanims == 1 && d->anims[0].n == 5 &&
	          d->nframes == 6 && !strcmp(d->anims[0].name, "walk"),
	      "a sheet of 4 × 2 cells drops the clear ones at the end");
	CHECK(doc_pixel(d, 0, 0, 0) == 1 && doc_pixel(d, 1, 0, 0) == 1 &&
	          doc_pixel(d, 2, 1, 0) == 2 && doc_pixel(d, 3, 2, 0) == 1 &&
	          doc_pixel(d, 4, 2, 0) == 0 && doc_pixel(d, 5, 2, 0) == 1 &&
	          d->frames[2].duration == 100 && d->anims[0].loop,
	      "the base is the first cell, and the animation has them all");
	doc_free(d);
	CHECK(import_image(&im, 17, 4, "Line", "walk", &d, &why) == -2 &&
	          why == IMPORT_SIZE,
	      "a cell bigger than the image is refused");
	image_free(&im);
	free(buf);
}

static void test_round_trip(void) {
	static const struct doc_color pal[3] = {
	    {{TTOA_FIXED, 0, 0, 0, 0, 0, 0}, ""},
	    {{TTOA_FIXED, 255, 1, 2, 3, 0, 0}, ""},
	    {{TTOA_FIXED, 90, 4, 5, 6, 0, 0}, ""}};
	struct doc *d, *back;
	struct image im;
	char err[DOC_ERR];
	void *buf;
	size_t len;
	int why, same = 1;

	if (doc_new(&d, 10, 9, pal, 3, "Line") < 0 ||
	    doc_anim_add(d, 0, "run") < 0 || doc_frames_copy(d, 1, 1, 0, 1) < 0)
		abort();
	doc_begin(d);
	doc_put(d, 1, 0, 0, 0, 1);
	doc_put(d, 1, 0, 9, 8, 2);
	doc_put(d, 2, 0, 5, 5, 1);
	doc_end(d);
	doc_flush(d);
	CHECK(export_build(d,
	                   &(struct export_opts){EXPORT_SHEET, 1, 0, 0, 0, 1, NULL},
	                   &buf, &len, err) == 0 &&
	          load(buf, len, &im) == 0 &&
	          import_image(&im, 10, 9, "Line", "run", &back, &why) == 0,
	      "an exported sheet imports again");
	for (int f = 1; f < 3 && same; f++)
		for (int y = 0; y < 9; y++)
			for (int x = 0; x < 10; x++)
				same &= color_of(back, doc_pixel(back, f, x, y)) ==
				        color_of(d, doc_pixel(d, f, x, y));
	CHECK(same && back->anims[0].n == 2, "with the same frames");
	doc_free(back);
	doc_free(d);
	image_free(&im);
	free(buf);
}

static void test_bad(void) {
	static const uint32_t pal[2] = {0, RED};
	static const uint8_t idx[4] = {1, 1, 0, 1};
	char err[DECODE_ERR];
	struct image im;
	size_t len;
	uint8_t *buf = encode(2, 2, pal, 2, idx, NULL, &len);

	CHECK(decode_png(buf, len) && !decode_png(buf + 1, len - 1),
	      "a png is told by its signature");
	CHECK(decode_image(buf, len - 20, &im, err) == -2 && err[0] && !im.mem,
	      "a cut png is refused with why");
	buf[30] ^= 0xff;
	CHECK(decode_image(buf, len, &im, err) == -2 && err[0], "and a broken one");
	free(buf);
}

static void test_name(void) {
	char n[64];

	import_name("art/My Cat (2).png", n, sizeof(n));
	CHECK(!strcmp(n, "My_Cat_2"), "a file name makes an animation name");
	import_name("/x/(?).png", n, sizeof(n));
	CHECK(!strcmp(n, "anim"), "with nothing left, anim");
	import_name("abcdefghijklmnopqrstuvwxyz0123456789.png", n, sizeof(n));
	CHECK(strlen(n) == 31 && doc_name_ok(n), "a long one is cut to 31");
}

static void test_toa(void) {
	static const struct doc_color pal[3] = {
	    {{TTOA_FIXED, 0, 0, 0, 0, 0, 0}, ""},
	    {{TTOA_FIXED, 255, 1, 2, 3, 0, 0}, ""},
	    {{TTOA_NAMED, 255, 4, 5, 6, 0, 0}, "accent"}};
	struct doc_color c = {{TTOA_FIXED, 255, 9, 8, 7, 0, 0}, ""};
	struct doc *d, *back;
	char err[DOC_ERR];
	void *buf, *toap, *cut;
	size_t len, plen;
	int why, same = 1, bad = 1;

	if (doc_new(&d, 10, 9, pal, 3, "Line") < 0 ||
	    doc_anim_add(d, 0, "run") < 0 || doc_frames_copy(d, 1, 1, 0, 1) < 0)
		abort();
	doc_begin(d);
	doc_put(d, 0, 0, 3, 3, 2);
	doc_put(d, 1, 0, 0, 0, 1);
	doc_put(d, 2, 0, 9, 8, 2);
	doc_end(d);
	doc_frame_color(d, 2, 1, &c);
	doc_flush(d);
	if (export_build(d, &(struct export_opts){EXPORT_TOA, 0, 0, 0, 0, 1, NULL},
	                 &buf, &len, err) < 0 ||
	    project_save(d, &toap, &plen, err) < 0)
		abort();
	CHECK(import_is_toa(buf, len) && !import_is_toa(toap, plen),
	      "a toa is told from a toap");
	CHECK(import_toa(buf, len, "Layer 1", &back, &why, err) == 0 &&
	          back->w == 10 && back->h == 9 && back->nlayers == 1 &&
	          !strcmp(back->layers[0].name, "Layer 1") && back->nframes == 3 &&
	          back->nanims == 1 && !strcmp(back->anims[0].name, "run") &&
	          back->anims[0].first == 1 && back->anims[0].n == 2 &&
	          back->anims[0].loop == d->anims[0].loop &&
	          back->frames[1].duration == d->frames[1].duration,
	      "a toa opens with its frames and animations");
	for (int f = 0; f < 3; f++)
		for (int y = 0; y < 9; y++)
			for (int x = 0; x < 10; x++)
				same &= doc_pixel(back, f, x, y) == doc_pixel(d, f, x, y);
	CHECK(same, "pixel for pixel");
	CHECK(back->pal[1].c.r == 1 && back->pal[2].c.kind == TTOA_NAMED &&
	          !strcmp(back->pal[2].name, "accent") &&
	          back->frames[2].npal == 1 && back->frames[2].pal[0].entry == 1 &&
	          back->frames[2].pal[0].color.c.r == 9 &&
	          back->frames[1].npal == 0,
	      "with its palette, its named colours and the changes of a frame");
	doc_free(back);
	for (size_t n = 0; n < len; n++) {
		if (!(cut = malloc(n + 1)))
			abort();
		memcpy(cut, buf, n);
		bad &= import_toa(cut, n, "Layer 1", &back, &why, err) == -2 && !back &&
		       why == IMPORT_BROKEN && err[0];
		free(cut);
	}
	CHECK(bad, "a cut toa is refused at every length, with why");
	free(toap);
	free(buf);
	doc_free(d);
}

int main(void) {
	test_indexed();
	test_true_color();
	test_sheet();
	test_round_trip();
	test_bad();
	test_name();
	test_toa();
	return test_summary();
}
