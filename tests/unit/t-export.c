#include <stdlib.h>
#include <string.h>

#include "anim.c"
#include "doc.c"
#include "export.c"
#include "gif.c"
#include "png.c"
#include "project.c"
#include "test.h"
#include "theme.c"
#include "tile.c"
#include "undo.c"

#define WUFFS_IMPLEMENTATION
#define WUFFS_CONFIG__STATIC_FUNCTIONS
#define WUFFS_CONFIG__MODULES
#define WUFFS_CONFIG__MODULE__BASE
#define WUFFS_CONFIG__MODULE__ADLER32
#define WUFFS_CONFIG__MODULE__CRC32
#define WUFFS_CONFIG__MODULE__DEFLATE
#define WUFFS_CONFIG__MODULE__ZLIB
#define WUFFS_CONFIG__MODULE__PNG
#define WUFFS_CONFIG__MODULE__GIF
#define WUFFS_CONFIG__MODULE__LZW
#include <wuffs-v0.4.c>

#define FRAMES_MAX 8
#define FLICKS_PER_MS 705600

struct decoded {
	int w, h, n, loops;
	int ms[FRAMES_MAX];
	uint32_t *px[FRAMES_MAX];
};

static struct doc_color pal[5] = {
    {{TTOA_FIXED, 0, 0, 0, 0, 0, 0}, ""},
    {{TTOA_FIXED, 255, 200, 10, 20, 0, 0}, ""},
    {{TTOA_FIXED, 128, 10, 200, 30, 0, 0}, ""},
    {{TTOA_FIXED, 64, 40, 50, 220, 0, 0}, ""},
    {{TTOA_NAMED, 255, 90, 100, 110, 0, 0}, "accent"},
};

static void freed(struct decoded *o) {
	for (int i = 0; i < o->n; i++)
		free(o->px[i]);
	memset(o, 0, sizeof(*o));
}

static int decode(const void *data, size_t len, struct decoded *o) {
	wuffs_base__io_buffer src =
	    wuffs_base__ptr_u8__reader((uint8_t *)data, len, true);
	wuffs_base__image_decoder *dec;
	wuffs_base__image_config ic = {0};
	wuffs_base__pixel_buffer pb = {0};
	wuffs_base__status st;
	void *owner;
	uint8_t *canvas = NULL, *work = NULL;
	size_t size;
	int rc = -1;

	memset(o, 0, sizeof(*o));
	if (len > 3 && !memcmp(data, "GIF", 3)) {
		wuffs_gif__decoder *g = wuffs_gif__decoder__alloc();

		owner = g;
		dec = wuffs_gif__decoder__upcast_as__wuffs_base__image_decoder(g);
	} else {
		wuffs_png__decoder *p = wuffs_png__decoder__alloc();

		owner = p;
		dec = wuffs_png__decoder__upcast_as__wuffs_base__image_decoder(p);
	}
	st = wuffs_base__image_decoder__decode_image_config(dec, &ic, &src);
	if (!wuffs_base__status__is_ok(&st))
		goto out;
	o->w = (int)wuffs_base__pixel_config__width(&ic.pixcfg);
	o->h = (int)wuffs_base__pixel_config__height(&ic.pixcfg);
	wuffs_base__pixel_config__set(
	    &ic.pixcfg, WUFFS_BASE__PIXEL_FORMAT__BGRA_NONPREMUL,
	    WUFFS_BASE__PIXEL_SUBSAMPLING__NONE, (uint32_t)o->w, (uint32_t)o->h);
	size = (size_t)o->w * (size_t)o->h * 4;
	canvas = calloc(1, size);
	work = malloc((size_t)wuffs_base__image_decoder__workbuf_len(dec).max_incl +
	              1);
	if (!canvas || !work)
		goto out;
	st = wuffs_base__pixel_buffer__set_from_slice(
	    &pb, &ic.pixcfg, wuffs_base__make_slice_u8(canvas, size));
	if (!wuffs_base__status__is_ok(&st))
		goto out;
	for (;;) {
		wuffs_base__frame_config fc = {0};

		st = wuffs_base__image_decoder__decode_frame_config(dec, &fc, &src);
		if (st.repr == wuffs_base__note__end_of_data)
			break;
		if (!wuffs_base__status__is_ok(&st) || o->n == FRAMES_MAX)
			goto out;
		st = wuffs_base__image_decoder__decode_frame(
		    dec, &pb, &src, WUFFS_BASE__PIXEL_BLEND__SRC,
		    wuffs_base__make_slice_u8(
		        work,
		        (size_t)wuffs_base__image_decoder__workbuf_len(dec).max_incl),
		    NULL);
		if (!wuffs_base__status__is_ok(&st))
			goto out;
		o->ms[o->n] =
		    (int)(wuffs_base__frame_config__duration(&fc) / FLICKS_PER_MS);
		if (!(o->px[o->n] = malloc(size)))
			goto out;
		memcpy(o->px[o->n], canvas, size);
		o->n++;
	}
	o->loops = (int)wuffs_base__image_decoder__num_animation_loops(dec);
	rc = 0;
out:
	free(canvas);
	free(work);
	free(owner);
	if (rc < 0)
		freed(o);
	return rc;
}

static uint32_t expect(const struct doc *d, int f, int x, int y, int gif) {
	uint32_t argb[TTOAP_PALETTE_MAX], c;
	int v = doc_pixel(d, f, x, y);

	theme_palette(NULL, d, f, argb);
	c = argb[v];
	if (v == 0 || c >> 24 == 0)
		return 0;
	if (gif)
		return c >> 24 < EXPORT_ALPHA_CUT ? 0 : 0xff000000u | (c & 0xffffff);
	return c;
}

static int same_frame(const struct doc *d, int f, const uint32_t *px,
                      int stride, int ox, int oy, int k, int gif) {
	for (int y = 0; y < d->h * k; y++)
		for (int x = 0; x < d->w * k; x++)
			if (px[(size_t)(oy + y) * (size_t)stride + (size_t)(ox + x)] !=
			    expect(d, f, x / k, y / k, gif))
				return 0;
	return 1;
}

static int clear_cell(const uint32_t *px, int stride, int ox, int oy, int w,
                      int h) {
	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x++)
			if (px[(size_t)(oy + y) * (size_t)stride + (size_t)(ox + x)])
				return 0;
	return 1;
}

static void put(struct doc *d, int f, int x, int y, int v) {
	doc_begin(d);
	doc_put(d, f, 0, x, y, v);
	doc_end(d);
	doc_flush(d);
}

static struct doc *sample(void) {
	struct doc *d;

	if (doc_new(&d, 5, 3, pal, 5, "Line") < 0)
		abort();
	for (int y = 0; y < 3; y++)
		for (int x = 0; x < 5; x++)
			put(d, 0, x, y, (x + y) % 5);
	if (doc_anim_add(d, 0, "walk") < 0 || doc_frames_copy(d, 1, 1, 0, 1) < 0 ||
	    doc_frames_copy(d, 1, 1, 0, 2) < 0 || doc_frames_ms(d, 1, 1, 40) < 0 ||
	    doc_frames_ms(d, 2, 1, 120) < 0 || doc_frames_ms(d, 3, 1, 300) < 0 ||
	    doc_anim_add(d, 1, "idle") < 0)
		abort();
	put(d, 2, 0, 0, 3);
	put(d, 3, 4, 2, 0);
	put(d, 3, 1, 1, 1);
	put(d, 4, 2, 0, 4);
	return d;
}

static int build(const struct doc *d, struct export_opts o, struct decoded *x) {
	char err[DOC_ERR];
	void *buf;
	size_t len;
	int rc = export_build(d, &o, &buf, &len, err);

	if (rc < 0)
		return rc;
	rc = decode(buf, len, x);
	free(buf);
	return rc;
}

static void test_png(void) {
	struct doc *d = sample();
	struct decoded x;
	char err[DOC_ERR];
	void *buf;
	size_t len;

	CHECK(build(d, (struct export_opts){EXPORT_PNG, 0, -1, 0, 0, 1, NULL},
	            &x) == 0 &&
	          x.w == 5 && x.h == 3 && x.n == 1 &&
	          same_frame(d, 0, x.px[0], 5, 0, 0, 1, 0),
	      "a png keeps every color, with its alpha");
	freed(&x);
	CHECK(build(d, (struct export_opts){EXPORT_PNG, 3, 0, 0, 0, 3, NULL}, &x) ==
	              0 &&
	          x.w == 15 && x.h == 9 &&
	          same_frame(d, 3, x.px[0], 15, 0, 0, 3, 0),
	      "a frame at three times its size");
	freed(&x);
	CHECK(
	    export_build(d, &(struct export_opts){EXPORT_PNG, 0, -1, 0, 0, 1, NULL},
	                 &buf, &len, err) == 0 &&
	        len > 33 && ((uint8_t *)buf)[24] == 4 && ((uint8_t *)buf)[25] == 3,
	    "five colors go in a palette of four bits");
	free(buf);
	CHECK(export_build(d,
	                   &(struct export_opts){EXPORT_PNG, 0, -1, 0, 0, 0, NULL},
	                   &buf, &len, err) == -2 &&
	          export_build(
	              d, &(struct export_opts){EXPORT_PNG, 9, -1, 0, 0, 1, NULL},
	              &buf, &len, err) == -2,
	      "a scale of zero and a missing frame are refused");
	doc_free(d);
}

static void test_sheet(void) {
	struct doc *d = sample();
	struct decoded x;
	char err[DOC_ERR];
	void *buf;
	size_t len;

	CHECK(build(d, (struct export_opts){EXPORT_SHEET, 1, 0, 0, 2, 2, NULL},
	            &x) == 0 &&
	          x.w == 20 && x.h == 12 &&
	          same_frame(d, 1, x.px[0], 20, 0, 0, 2, 0) &&
	          same_frame(d, 2, x.px[0], 20, 10, 0, 2, 0) &&
	          same_frame(d, 3, x.px[0], 20, 0, 6, 2, 0) &&
	          clear_cell(x.px[0], 20, 10, 6, 10, 6),
	      "a sheet of two columns leaves the last cell clear");
	freed(&x);
	CHECK(build(d, (struct export_opts){EXPORT_SHEET, 1, 0, 0, 0, 1, NULL},
	            &x) == 0 &&
	          x.w == 15 && x.h == 3,
	      "without columns the sheet is one row");
	freed(&x);
	CHECK(build(d, (struct export_opts){EXPORT_SHEET, 0, -1, 1, 0, 1, NULL},
	            &x) == 0 &&
	          x.w == 15 && x.h == 9 &&
	          same_frame(d, 0, x.px[0], 15, 0, 0, 1, 0) &&
	          clear_cell(x.px[0], 15, 5, 0, 10, 3) &&
	          same_frame(d, 3, x.px[0], 15, 10, 3, 1, 0) &&
	          same_frame(d, 4, x.px[0], 15, 0, 6, 1, 0),
	      "all the animations: the base, then a row each");
	freed(&x);
	CHECK(export_build(
	          d, &(struct export_opts){EXPORT_SHEET, 0, -1, 1, 0, 16, NULL},
	          &buf, &len, err) == 0,
	      "a big scale still fits");
	free(buf);
	doc_free(d);
	if (doc_new(&d, 2048, 2048, pal, 5, "Line") < 0)
		abort();
	CHECK(export_build(d,
	                   &(struct export_opts){EXPORT_PNG, 0, -1, 0, 0, 9, NULL},
	                   &buf, &len, err) == -2 &&
	          !err[0],
	      "an image too big is refused");
	doc_free(d);
}

static void test_gif(void) {
	struct doc *d = sample();
	struct decoded x;

	CHECK(build(d, (struct export_opts){EXPORT_GIF, 1, 0, 0, 0, 1, NULL}, &x) ==
	              0 &&
	          x.w == 5 && x.h == 3 && x.n == 3 && x.loops == 0 &&
	          same_frame(d, 1, x.px[0], 5, 0, 0, 1, 1) &&
	          same_frame(d, 2, x.px[1], 5, 0, 0, 1, 1) &&
	          same_frame(d, 3, x.px[2], 5, 0, 0, 1, 1),
	      "a gif has every frame, and half alpha is either solid or clear");
	CHECK(x.ms[0] == 40 && x.ms[1] == 120 && x.ms[2] == 300,
	      "a gif keeps the times");
	freed(&x);
	doc_anim_set(d, 0, "walk", 0);
	CHECK(build(d, (struct export_opts){EXPORT_GIF, 1, 0, 0, 0, 2, NULL}, &x) ==
	              0 &&
	          x.loops == 1 && x.w == 10 &&
	          same_frame(d, 3, x.px[2], 10, 0, 0, 2, 1),
	      "an animation without loop plays once");
	freed(&x);
	doc_free(d);
}

static void test_apng(void) {
	struct doc *d = sample();
	struct decoded x;

	CHECK(build(d, (struct export_opts){EXPORT_APNG, 1, 0, 0, 0, 1, NULL},
	            &x) == 0 &&
	          x.n == 3 && x.loops == 0 &&
	          same_frame(d, 1, x.px[0], 5, 0, 0, 1, 0) &&
	          same_frame(d, 2, x.px[1], 5, 0, 0, 1, 0) &&
	          same_frame(d, 3, x.px[2], 5, 0, 0, 1, 0) && x.ms[1] == 120,
	      "an apng keeps the frames, the alpha and the times");
	freed(&x);
	CHECK(build(d, (struct export_opts){EXPORT_APNG, 0, -1, 0, 0, 1, NULL},
	            &x) == 0 &&
	          x.n == 1 && same_frame(d, 0, x.px[0], 5, 0, 0, 1, 0),
	      "the base alone is one frame");
	freed(&x);
	doc_free(d);
}

static struct doc *colorful(void) {
	struct doc_color c[TTOAP_PALETTE_MAX] = {
	    {{TTOA_FIXED, 0, 0, 0, 0, 0, 0}, ""}};
	struct doc *d;

	for (int i = 1; i < 201; i++)
		c[i] = (struct doc_color){
		    {TTOA_FIXED, 255, (uint8_t)i, (uint8_t)(i * 7), 3, 0, 0}, ""};
	if (doc_new(&d, 20, 10, c, 201, "Line") < 0)
		abort();
	for (int i = 0; i < 200; i++)
		put(d, 0, i % 20, i / 20, i + 1);
	if (doc_anim_add(d, 0, "glow") < 0 || doc_frames_copy(d, 1, 1, 0, 1) < 0)
		abort();
	for (int i = 1; i < 101; i++) {
		struct doc_color n = c[i];

		n.c.b = 250;
		if (doc_frame_color(d, 2, i, &n) < 0)
			abort();
	}
	return d;
}

static void test_many(void) {
	struct doc *d = colorful();
	struct decoded x;
	char err[DOC_ERR];
	void *buf;
	size_t len;

	CHECK(build(d, (struct export_opts){EXPORT_SHEET, 1, 0, 0, 0, 1, NULL},
	            &x) == 0 &&
	          same_frame(d, 1, x.px[0], 40, 0, 0, 1, 0) &&
	          same_frame(d, 2, x.px[0], 40, 20, 0, 1, 0),
	      "more than 256 colors in a sheet go as true color");
	freed(&x);
	CHECK(export_build(d,
	                   &(struct export_opts){EXPORT_SHEET, 1, 0, 0, 0, 1, NULL},
	                   &buf, &len, err) == 0 &&
	          ((uint8_t *)buf)[25] == 6,
	      "and the png says so");
	free(buf);
	CHECK(build(d, (struct export_opts){EXPORT_GIF, 1, 0, 0, 0, 1, NULL}, &x) ==
	              0 &&
	          x.n == 2 && same_frame(d, 1, x.px[0], 20, 0, 0, 1, 1) &&
	          same_frame(d, 2, x.px[1], 20, 0, 0, 1, 1),
	      "a gif gives each frame its own colors");
	freed(&x);
	CHECK(build(d, (struct export_opts){EXPORT_APNG, 1, 0, 0, 0, 1, NULL},
	            &x) == 0 &&
	          x.n == 2 && same_frame(d, 2, x.px[1], 20, 0, 0, 1, 0),
	      "an apng with many colors is true color");
	freed(&x);
	doc_free(d);
}

static void test_lzw(void) {
	struct doc *d;
	struct decoded x;
	uint32_t seed = 7;

	{
		struct doc_color c[TTOAP_PALETTE_MAX] = {
		    {{TTOA_FIXED, 0, 0, 0, 0, 0, 0}, ""}};

		for (int i = 1; i < 256; i++)
			c[i] = (struct doc_color){
			    {TTOA_FIXED, 255, (uint8_t)i, (uint8_t)(255 - i), 9, 0, 0}, ""};
		if (doc_new(&d, 160, 120, c, 256, "Line") < 0)
			abort();
	}
	doc_begin(d);
	for (int y = 0; y < 120; y++)
		for (int i = 0; i < 160; i++) {
			seed = seed * 1103515245u + 12345u;
			doc_put(d, 0, 0, i, y, y < 60 ? (int)(seed >> 16) % 256 : 5);
		}
	doc_end(d);
	doc_flush(d);
	CHECK(build(d, (struct export_opts){EXPORT_GIF, 0, -1, 0, 0, 1, NULL},
	            &x) == 0 &&
	          x.n == 1 && same_frame(d, 0, x.px[0], 160, 0, 0, 1, 1),
	      "noise and long runs fill the lzw table and start it again");
	freed(&x);
	doc_free(d);
}

static void test_toa(void) {
	struct doc *d = sample();
	char err[DOC_ERR];
	struct ttoa t;
	void *buf;
	size_t len;

	CHECK(export_build(d,
	                   &(struct export_opts){EXPORT_TOA, 0, -1, 0, 0, 1, NULL},
	                   &buf, &len, err) == 0 &&
	          ttoa_open(buf, len, &t) == 0 && t.width == 5 && t.nanims == 2,
	      "the toa holds the base and the animations");
	free(buf);
	CHECK(!strcmp(export_ext(EXPORT_GIF), "gif") &&
	          !strcmp(export_ext(EXPORT_APNG), "png") &&
	          !strcmp(export_ext(EXPORT_TOA), "toa"),
	      "each kind has its extension");
	doc_free(d);
}

int main(void) {
	test_png();
	test_sheet();
	test_gif();
	test_apng();
	test_many();
	test_lzw();
	test_toa();
	return test_summary();
}
