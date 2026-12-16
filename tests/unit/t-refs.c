#include <stdlib.h>
#include <string.h>

#include "anim.c"
#include "decode.c"
#include "doc.c"
#include "png.c"
#include "project.c"
#include "refs.c"
#include "test.h"
#include "tile.c"
#include "undo.c"

#define RED 0xffff0000u
#define BLUE 0xff0000ffu

static void *encode(int w, int h, const uint32_t *argb, size_t *len) {
	struct png p;
	void *out = NULL;

	if (png_begin(&p, w, h, NULL, 0, 0, 0) < 0 ||
	    png_frame(&p, NULL, argb, 0) < 0 || png_end(&p, &out, len) < 0)
		abort();
	png_free(&p);
	return out;
}

static void test_cache(void) {
	uint32_t px[4] = {RED, BLUE, BLUE, RED};
	struct refs c = {0};
	char err[DECODE_ERR], path[8];
	const struct ref *r;
	size_t len;
	void *png = encode(2, 2, px, &len);
	uint32_t s;

	CHECK(refs_put(&c, "a", png, len, NULL, err) == 0, "a png is kept");
	r = refs_get(&c, "a");
	CHECK(r && !r->bad && r->im.w == 2 && r->im.argb[1] == BLUE &&
	          r->nraw == len && !memcmp(r->raw, png, len),
	      "with its pixels and its bytes");
	s = r->serial;
	CHECK(refs_put(&c, "a", png, len, NULL, err) == 0 &&
	          refs_get(&c, "a")->serial != s,
	      "loading it again gives a new serial");
	CHECK(refs_put(&c, "gone", NULL, 0, NULL, err) == -2 &&
	          refs_get(&c, "gone")->bad,
	      "a file that cannot be read is marked");
	CHECK(refs_put(&c, "cut", png, len / 2, NULL, err) == -2 && err[0] &&
	          refs_get(&c, "cut")->bad && !refs_get(&c, "cut")->raw,
	      "and so is a broken one, with why");
	for (int i = 0; i < REFS_CACHE; i++) {
		snprintf(path, sizeof(path), "n%d", i);
		refs_put(&c, path, png, len, "a", err);
	}
	CHECK(refs_get(&c, "a") && !refs_get(&c, "gone") && !refs_get(&c, "n0"),
	      "when full the oldest goes, never the one kept");
	refs_clear(&c);
	CHECK(!refs_get(&c, "a") && !refs_get(&c, "n3"), "clearing empties it");
	free(png);
}

static void test_shrink(void) {
	int w = REFS_SIDE * 2 + 4;
	uint32_t *px = malloc((size_t)w * 2 * sizeof(*px));
	struct refs c = {0};
	char err[DECODE_ERR];
	const struct ref *r;
	size_t len;
	void *png;

	for (int i = 0; i < w * 2; i++)
		px[i] = i % w < w / 2 ? RED : BLUE;
	png = encode(w, 2, px, &len);
	CHECK(refs_put(&c, "big", png, len, NULL, err) == 0, "a big image is kept");
	r = refs_get(&c, "big");
	CHECK(r->im.w == REFS_SIDE && r->im.h == 1 && !r->raw,
	      "made smaller, without its bytes");
	CHECK(r->im.argb[0] == RED && r->im.argb[REFS_SIDE - 1] == BLUE,
	      "and still the same picture");
	refs_clear(&c);
	free(png);
	free(px);
}

static void test_zoom(void) {
	CHECK(refs_fit(100, 50, 300, 300) == 3 * REFS_UNIT,
	      "a small image fits at a whole zoom");
	CHECK(refs_fit(1000, 1000, 300, 300) == 19, "a big one below one");
	CHECK(refs_fit(1, 1, 5000, 5000) == REFS_ZOOM_MAX, "up to the most");
	CHECK(refs_fit(100000, 1, 1, 1) == 1, "and down to the least");
	CHECK(refs_zoom_step(19, 1) == 38 && refs_zoom_step(38, 1) == REFS_UNIT &&
	          refs_zoom_step(REFS_UNIT, 1) == 2 * REFS_UNIT &&
	          refs_zoom_step(REFS_ZOOM_MAX, 1) == REFS_ZOOM_MAX,
	      "zooming in doubles and stops at one and at the most");
	CHECK(refs_zoom_step(3 * REFS_UNIT, 0) == REFS_UNIT &&
	          refs_zoom_step(REFS_UNIT, 0) == 32 && refs_zoom_step(1, 0) == 1,
	      "zooming out halves, in whole steps above one");
}

static void test_trace(void) {
	uint32_t two[2] = {RED, BLUE}, out[16], four[16], half[2] = {0, RED};
	struct image im = {2, 1, two, NULL, {0}, 0, NULL};
	int ok = 1;

	CHECK(refs_trace(&im, 4, 4, out) == 0, "an image is traced");
	for (int y = 0; y < 4; y++)
		for (int x = 0; x < 4; x++)
			ok &= out[y * 4 + x] == (y == 0 || y == 3 ? 0 : x < 2 ? RED : BLUE);
	CHECK(ok, "fitted and centred, the margins clear");
	for (int i = 0; i < 16; i++)
		four[i] = (i + i / 4) & 1 ? BLUE : RED;
	im = (struct image){4, 4, four, NULL, {0}, 0, NULL};
	refs_trace(&im, 2, 2, out);
	CHECK(out[0] == 0xff800080u && out[3] == 0xff800080u,
	      "made smaller it takes the mean");
	im = (struct image){2, 1, half, NULL, {0}, 0, NULL};
	refs_trace(&im, 1, 1, out);
	CHECK(out[0] == 0x80ff0000u, "clear pixels lower the alpha, not the color");
	im.w = 0;
	CHECK(refs_trace(&im, 1, 1, out) == -2, "an empty image is refused");
}

static void test_nearest(void) {
	uint32_t pal[4] = {0xff102030u, 0xff000000u, 0xffffffffu, RED};

	CHECK(refs_nearest(pal, 4, 0xfff01010u) == 3, "the nearest color wins");
	CHECK(refs_nearest(pal, 4, 0xff102030u) == 1, "the clear entry never");
	CHECK(refs_nearest(pal, 1, RED) == -1, "with nothing else, none");
}

static void test_doc(void) {
	struct doc *d = NULL, *e = NULL;
	char err[DOC_ERR];
	void *buf;
	size_t len;

	struct doc_color pal[2] = {{{TTOA_FIXED, 0, 0, 0, 0, 0, 0}, ""},
	                           {{TTOA_FIXED, 255, 9, 9, 9, 0, 0}, ""}};

	if (doc_new(&d, 8, 8, pal, 2, "ink") < 0)
		abort();
	CHECK(doc_ref_add(d, "a.png") == 0 && doc_ref_add(d, "/b.jpg") == 1,
	      "references are added");
	CHECK(doc_ref_add(d, "a.png") == 0 && d->nrefs == 2,
	      "the same path is not added twice");
	CHECK(doc_ref_add(d, "") == -2, "an empty path is refused");
	CHECK(doc_undo(d) == 1 && d->nrefs == 1 && doc_redo(d) == 1 &&
	          d->nrefs == 2 && !strcmp(d->refs[1], "/b.jpg"),
	      "adding is undone and redone");
	CHECK(doc_ref_del(d, 0) == 0 && d->nrefs == 1 &&
	          !strcmp(d->refs[0], "/b.jpg") && doc_ref_find(d, "a.png") < 0,
	      "a reference is removed");
	CHECK(doc_undo(d) == 1 && d->nrefs == 2 && !strcmp(d->refs[0], "a.png"),
	      "and put back in its place");
	CHECK(project_save(d, &buf, &len, err) == 0 &&
	          project_load(buf, len, &e, err) == 0 && e->nrefs == 2 &&
	          !strcmp(e->refs[0], "a.png") && !strcmp(e->refs[1], "/b.jpg"),
	      "the paths are saved");
	CHECK(doc_ref_add(e, "c.png") == 2 && e->nrefs == 3,
	      "and a loaded drawing takes more");
	doc_redo(d);
	doc_undo(d);
	doc_undo(d);
	CHECK(doc_ref_add(d, "z.png") == 1 && d->nrefs == 2,
	      "a new step drops what was undone");
	free(buf);
	doc_free(e);
	doc_free(d);
}

int main(void) {
	test_cache();
	test_shrink();
	test_zoom();
	test_trace();
	test_nearest();
	test_doc();
	return test_summary();
}
