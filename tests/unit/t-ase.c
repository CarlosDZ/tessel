#include <stdlib.h>
#include <string.h>

#include "anim.c"
#include "ase.c"
#include "asefile.h"
#include "doc.c"
#include "import.c"
#include "project.c"
#include "test.h"
#include "text-langs.c"
#include "text.c"
#include "tile.c"
#include "undo.c"

#define RED 0xffe01010u
#define GREEN 0xff10e010u
#define BLUE 0xff1010e0u
#define BLACK 0xff000000u
#define GLASS 0x804060ffu

static int import(struct af *b, struct doc **d) {
	int why;

	af_end(b);
	return ase_import(b->p, b->n, "Layer {1}", "my_cat", d, &why) == 0 ? 0
	                                                                   : -why;
}

static uint32_t argb(const struct doc *d, int v) {
	const struct ttoa_color *c = &d->pal[v].c;

	return v <= 0 ? 0
	              : (uint32_t)c->alpha << 24 | (uint32_t)c->r << 16 |
	                    (uint32_t)c->g << 8 | c->b;
}

static uint32_t at(const struct doc *d, int f, int l, int x, int y) {
	return argb(d, doc_get(d, f, l, x, y));
}

static int saves(const struct doc *d) {
	char err[DOC_ERR];
	struct doc *back;
	void *buf;
	size_t len;
	int ok;

	if (project_save((struct doc *)d, &buf, &len, err) < 0)
		return 0;
	ok = project_load(buf, len, &back, err) == 0;
	if (ok)
		doc_free(back);
	free(buf);
	return ok;
}

static void rich(struct af *b) {
	static const uint32_t pal[4] = {BLACK, RED, GREEN, BLUE};
	static const struct af_tag tags[3] = {
	    {0, 2, 0, 0, "walk"}, {1, 2, 2, 0, "walk"}, {0, 1, 1, 2, "hop it!"}};
	uint8_t back[16] = {1}, line[4] = {2, 0, 0, 3}, edge[4] = {3, 3, 3, 2},
	        low[4] = {1, 1, 1, 1};

	af_header(b, 3, 4, 4, 8, 1, 0);
	af_frame(b, 100);
	af_pal(b, 4, pal);
	af_layer(b, 1 | 2 | 8, 0, 0, 0, 255, "Back", 0);
	af_layer(b, 1 | 2, 0, 0, 0, 255, "Line", 0);
	af_cel(b, 0, 0, 0, 4, 4, back, 1);
	af_cel(b, 1, 1, 1, 2, 2, line, 1);
	af_tags(b, 3, tags);
	af_frame_end(b);
	af_frame(b, 150);
	af_link(b, 0, 0);
	af_cel(b, 1, -1, -1, 2, 2, edge, 1);
	af_frame_end(b);
	af_frame(b, 200);
	af_cel_full(b, 1, 2, 2, 255, 0, 2, 2, low, 1, 0);
	af_frame_end(b);
}

static void test_indexed(void) {
	struct af b;
	struct doc *d;

	rich(&b);
	CHECK(import(&b, &d) == 0 && d->w == 4 && d->h == 4 && d->nlayers == 2 &&
	          !strcmp(d->layers[0].name, "Line") &&
	          !strcmp(d->layers[1].name, "Back"),
	      "layers come with their names, the top one first");
	CHECK(d->npal == 5 && argb(d, 1) == RED && argb(d, 2) == GREEN &&
	          argb(d, 3) == BLUE && argb(d, 4) == BLACK,
	      "the palette keeps its order, and the clear index is clear");
	CHECK(at(d, 0, 0, 1, 1) == GREEN && at(d, 0, 0, 2, 2) == BLUE &&
	          at(d, 0, 0, 2, 1) == 0 && at(d, 0, 1, 0, 0) == RED &&
	          at(d, 0, 1, 1, 1) == BLACK,
	      "the base is the first frame, and the background is opaque");
	CHECK(d->nanims == 3 && d->nframes == 10 &&
	          !strcmp(d->anims[0].name, "walk") &&
	          !strcmp(d->anims[1].name, "walk-2") &&
	          !strcmp(d->anims[2].name, "hop_it"),
	      "tags are animations, with names that fit and do not clash");
	CHECK(d->anims[0].first == 1 && d->anims[0].n == 3 && d->anims[0].loop &&
	          d->anims[1].first == 4 && d->anims[1].n == 2 &&
	          d->anims[1].loop && d->anims[2].first == 6 &&
	          d->anims[2].n == 4 && !d->anims[2].loop,
	      "a ping-pong of two frames and a reverse played twice");
	CHECK(d->frames[0].duration == 0 && d->frames[1].duration == 100 &&
	          d->frames[3].duration == 200 && d->frames[6].duration == 150 &&
	          d->frames[7].duration == 100,
	      "each frame keeps its time");
	CHECK(at(d, 2, 1, 0, 0) == RED && at(d, 2, 0, 0, 0) == GREEN &&
	          at(d, 2, 0, 1, 1) == 0 && at(d, 3, 0, 3, 3) == RED &&
	          at(d, 3, 1, 0, 0) == 0,
	      "a linked cel, one off the edge and a raw one");
	CHECK(at(d, 9, 0, 1, 1) == GREEN && d->hist.n == 0 && saves(d),
	      "and it saves as a project");
	doc_free(d);
	free(b.p);
}

static void test_true_color(void) {
	static const uint32_t pal[2] = {0xff112233u, RED};
	uint8_t ref[24], glass[4] = {0x40, 0x60, 0xff, 0x80},
	                 top[8] = {0xe0, 0x10, 0x10, 0xff, 0xff, 0xff, 0xff, 0};
	struct af b;
	struct doc *d;

	memset(ref, 0x80, sizeof(ref));
	af_header(&b, 1, 3, 2, 32, 1 | 2, 0);
	af_frame(&b, 100);
	af_pal(&b, 2, pal);
	af_layer(&b, 1 | 2 | 64, 0, 0, 0, 128, "Ref", 0);
	af_layer(&b, 2, 1, 0, 0, 255, "Group", 0);
	af_layer(&b, 1 | 2, 0, 1, 0, 255, "Inside", 0);
	af_layer(&b, 1, 0, 0, 0, 255, "", 0);
	af_cel(&b, 0, 0, 0, 3, 2, ref, 4);
	af_cel(&b, 2, 0, 0, 1, 1, glass, 4);
	af_cel(&b, 3, 1, 0, 2, 1, top, 4);
	af_frame_end(&b);
	CHECK(import(&b, &d) == 0 && d->nlayers == 2 &&
	          !strcmp(d->layers[0].name, "Layer 2") &&
	          !strcmp(d->layers[1].name, "Inside") && d->nanims == 0,
	      "groups and reference layers go, and a layer with no name gets one");
	CHECK(d->layers[1].flags == DOC_HIDDEN && d->layers[0].flags == DOC_LOCKED,
	      "a hidden group hides what it holds, and a layer can be locked");
	CHECK(d->npal == 4 && argb(d, 1) == 0xff112233u && argb(d, 2) == RED &&
	          argb(d, 3) == GLASS && at(d, 0, 1, 0, 0) == GLASS &&
	          at(d, 0, 0, 1, 0) == RED && at(d, 0, 0, 2, 0) == 0,
	      "true color brings its palette first and the alpha of each color");
	doc_free(d);
	free(b.p);
}

static void test_gray(void) {
	static const uint8_t rgb[6] = {63, 0, 0, 0, 63, 0};
	uint8_t px[4] = {0x40, 255, 0x90, 0};
	struct af b;
	struct doc *d;

	af_header(&b, 1, 2, 1, 16, 0, 0);
	af_frame(&b, 100);
	af_old_pal(&b, 0x0011, 0, 2, rgb);
	af_layer(&b, 1 | 2, 0, 0, 0, 77, "Gray", 0);
	af_cel(&b, 0, 0, 0, 2, 1, px, 2);
	af_frame_end(&b);
	CHECK(import(&b, &d) == 0 && d->npal == 4 && argb(d, 1) == 0xffff0000u &&
	          argb(d, 2) == 0xff00ff00u && at(d, 0, 0, 0, 0) == 0xff404040u &&
	          at(d, 0, 0, 1, 0) == 0,
	      "gray, with an old palette of 6 bits and no opacity to check");
	doc_free(d);
	free(b.p);
}

static void test_tilemap(void) {
	uint32_t tiles[8] = {0,           0,           0,           0,
	                     0xff0000aau, 0xff0000bbu, 0xff0000ccu, 0xff0000ddu},
	         map[4] = {1, 1 | AF_XFLIP, 1 | AF_YFLIP, 1 | AF_DFLIP};
	static const uint32_t want[16] = {0xaa, 0xbb, 0xbb, 0xaa, 0xcc, 0xdd,
	                                  0xdd, 0xcc, 0xcc, 0xdd, 0xaa, 0xcc,
	                                  0xaa, 0xbb, 0xbb, 0xdd};
	uint8_t px[32];
	struct af b;
	struct doc *d;
	int same = 1;

	for (int i = 0; i < 8; i++) {
		px[i * 4] = (uint8_t)(tiles[i] >> 16);
		px[i * 4 + 1] = (uint8_t)(tiles[i] >> 8);
		px[i * 4 + 2] = (uint8_t)tiles[i];
		px[i * 4 + 3] = (uint8_t)(tiles[i] >> 24);
	}
	af_header(&b, 1, 4, 4, 32, 1, 0);
	af_frame(&b, 100);
	af_tileset(&b, 7, 2, 2, 2, px, 4);
	af_layer(&b, 1 | 2, 2, 0, 0, 255, "Map", 7);
	af_tilemap(&b, 0, 0, 0, 2, 2, map);
	af_frame_end(&b);
	CHECK(import(&b, &d) == 0, "a tilemap imports");
	for (int i = 0; i < 16; i++)
		same &= at(d, 0, 0, i % 4, i / 4) == (0xff000000u | want[i]);
	CHECK(same, "with its tiles flipped as Aseprite flips them");
	doc_free(d);
	free(b.p);
	af_header(&b, 1, 4, 4, 32, 1, 0);
	af_frame(&b, 100);
	af_chunk(&b, 0x2023);
	af_u32(&b, 7);
	af_u32(&b, 1);
	af_u32(&b, 2);
	af_u16(&b, 2);
	af_u16(&b, 2);
	af_zero(&b, 16);
	af_str(&b, "far");
	af_u32(&b, 1);
	af_u32(&b, 7);
	af_chunk_end(&b);
	af_layer(&b, 1 | 2, 2, 0, 0, 255, "Map", 7);
	af_tilemap(&b, 0, 0, 0, 2, 2, map);
	af_frame_end(&b);
	CHECK(import(&b, &d) == -IMPORT_EXTERNAL && !d,
	      "tiles kept in another file are refused");
	free(b.p);
}

static void test_directions(void) {
	static const struct af_tag tags[6] = {
	    {0, 3, 2, 0, "pp"},  {0, 3, 2, 1, "pp1"}, {1, 2, 2, 3, "pp3"},
	    {0, 2, 3, 0, "ppr"}, {0, 2, 1, 0, "rev"}, {2, 3, 0, 2, "fwd2"}};
	static const char *want[6] = {"012321", "0123", "1212",
	                              "2101",   "210",  "2323"};
	static const int loops[6] = {1, 0, 0, 1, 1, 0};
	uint32_t pal[5] = {0, 0xff000001u, 0xff000002u, 0xff000003u, 0xff000004u};
	struct af b;
	struct doc *d;
	int same = 1;

	af_header(&b, 4, 1, 1, 8, 1, 0);
	for (int f = 0; f < 4; f++) {
		uint8_t v = (uint8_t)(f + 1);

		af_frame(&b, 10 + f);
		if (f == 0) {
			af_pal(&b, 5, pal);
			af_layer(&b, 1 | 2, 0, 0, 0, 255, "Dot", 0);
			af_tags(&b, 6, tags);
		}
		af_cel(&b, 0, 0, 0, 1, 1, &v, 1);
		af_frame_end(&b);
	}
	CHECK(import(&b, &d) == 0 && d->nanims == 6, "six tags");
	for (int a = 0; a < 6 && same; a++) {
		same &= d->anims[a].n == (int)strlen(want[a]) &&
		        d->anims[a].loop == loops[a];
		for (int k = 0; k < d->anims[a].n && same; k++)
			same &= at(d, d->anims[a].first + k, 0, 0, 0) ==
			            0xff000001u + (uint32_t)(want[a][k] - '0') &&
			        d->frames[d->anims[a].first + k].duration ==
			            10 + want[a][k] - '0';
	}
	CHECK(same, "forward, reverse and ping-pong, looped or repeated");
	CHECK(saves(d), "and they save");
	doc_free(d);
	free(b.p);
}

static void test_untagged(void) {
	uint8_t v = 1;
	struct af b;
	struct doc *d;

	af_header(&b, 3, 1, 1, 8, 1, 0);
	for (int f = 0; f < 3; f++) {
		af_frame(&b, 0);
		if (f == 0)
			af_layer(&b, 1 | 2, 0, 0, 0, 255, "Dot", 0);
		if (f != 1)
			af_cel(&b, 0, 0, 0, 1, 1, &v, 1);
		af_frame_end(&b);
	}
	CHECK(import(&b, &d) == 0 && d->nanims == 1 &&
	          !strcmp(d->anims[0].name, "my_cat") && d->anims[0].n == 3 &&
	          d->anims[0].loop && d->frames[1].duration == DOC_FRAME_MS &&
	          at(d, 2, 0, 0, 0) == 0 && at(d, 3, 0, 0, 0) == BLACK,
	      "with no tags, one animation of every frame takes the file name");
	doc_free(d);
	free(b.p);
	af_header(&b, 1, 1, 1, 32, 1, 0);
	af_frame(&b, 100);
	af_frame_end(&b);
	CHECK(import(&b, &d) == 0 && d->nanims == 0 && d->nframes == 1 &&
	          d->nlayers == 1 && !strcmp(d->layers[0].name, "Layer 1"),
	      "one frame and no layers make an empty drawing");
	doc_free(d);
	free(b.p);
}

static void test_big_palette(void) {
	uint32_t pal[256];
	uint8_t px[12] = {200, 200, 200, 255, 5, 5, 5, 255, 1, 2, 3, 255};
	struct af b;
	struct doc *d;

	for (int i = 0; i < 256; i++)
		pal[i] = 0xff000000u | (uint32_t)i * 0x010101u;
	af_header(&b, 1, 3, 1, 32, 1, 0);
	af_frame(&b, 100);
	af_pal(&b, 256, pal);
	af_layer(&b, 1 | 2, 0, 0, 0, 255, "Dot", 0);
	af_cel(&b, 0, 0, 0, 3, 1, px, 4);
	af_frame_end(&b);
	CHECK(import(&b, &d) == 0 && d->npal == 4 && argb(d, 1) == 0xff050505u &&
	          argb(d, 2) == 0xffc8c8c8u && argb(d, 3) == 0xff010203u,
	      "a palette too big keeps the colors in use, in its order");
	doc_free(d);
	free(b.p);
}

static int refused(int what) {
	uint8_t px[4] = {1, 2, 3, 255};
	struct af b;
	struct doc *d;
	int rc;

	af_header(&b, 2, 1, 1, 32, what == 1 ? 1 : what == 5 ? 2 : 0, 0);
	af_frame(&b, 100);
	af_layer(&b, 1, 1, 0, what == 4 || what == 5 ? 3 : 0, what == 6 ? 10 : 255,
	         "Group", 0);
	af_layer(&b, 1 | 2, 0, 1, what == 2 ? 1 : 0, what <= 1 ? 128 : 255, "Dot",
	         0);
	af_cel_full(&b, 1, 0, 0, what == 3 ? 200 : 255, what == 7 ? 1 : 0, 1, 1, px,
	            4, 1);
	af_frame_end(&b);
	af_frame(&b, 100);
	if (what == 8)
		af_link(&b, 1, 1);
	af_frame_end(&b);
	rc = import(&b, &d);
	if (!rc)
		doc_free(d);
	free(b.p);
	return rc;
}

static void test_refused(void) {
	uint8_t many[300 * 4];
	struct af b;
	struct doc *d;

	CHECK(refused(1) == -IMPORT_OPACITY && refused(0) == 0,
	      "a layer below full opacity is refused, when the file says so");
	CHECK(refused(2) == -IMPORT_BLEND && refused(3) == -IMPORT_OPACITY,
	      "and so are a blend mode and a cel below full opacity");
	CHECK(refused(5) == -IMPORT_BLEND && refused(4) == 0 && refused(6) == 0,
	      "a group only counts when the file says its fields hold");
	CHECK(refused(7) == -IMPORT_ORDER && refused(8) == -IMPORT_BROKEN,
	      "a cel that moves its layer, and a link to its own frame");
	for (int i = 0; i < 300; i++) {
		many[i * 4] = (uint8_t)i;
		many[i * 4 + 1] = (uint8_t)(i >> 8);
		many[i * 4 + 2] = 7;
		many[i * 4 + 3] = 255;
	}
	af_header(&b, 1, 300, 1, 32, 1, 0);
	af_frame(&b, 100);
	af_layer(&b, 1 | 2, 0, 0, 0, 255, "Dot", 0);
	af_cel(&b, 0, 0, 0, 300, 1, many, 4);
	af_frame_end(&b);
	CHECK(import(&b, &d) == -IMPORT_COLORS, "more than 255 colors");
	free(b.p);
	af_header(&b, 1, 2049, 1, 32, 1, 0);
	af_frame(&b, 100);
	af_frame_end(&b);
	CHECK(import(&b, &d) == -IMPORT_SIZE, "wider than 2048");
	b.p[128 + 4] = 0;
	CHECK(import(&b, &d) == -IMPORT_SIZE, "is too big before it is broken");
	free(b.p);
	af_header(&b, 1, 2, 2, 32, 1, 0);
	af_frame(&b, 100);
	af_frame_end(&b);
	b.p[128 + 4] = 0;
	CHECK(import(&b, &d) == -IMPORT_BROKEN && !d, "a frame with no magic");
	CHECK(!ase_is(b.p + 1, b.n - 1) && ase_is(b.p, b.n),
	      "and a file is told by its magic");
	free(b.p);
}

static void test_broken(void) {
	struct af rich_file, b;
	int bad = 0, kept = 0;

	rich(&rich_file);
	af_end(&rich_file);
	for (size_t n = 0; n < rich_file.n; n++) {
		struct doc *d;
		int why;

		if (ase_import(rich_file.p, n, "Layer {1}", "x", &d, &why) == 0) {
			kept += saves(d);
			doc_free(d);
		} else
			bad += why == IMPORT_BROKEN;
	}
	CHECK(bad == (int)rich_file.n - kept, "a file cut anywhere is broken");
	b = rich_file;
	b.p = malloc(rich_file.n);
	bad = 0;
	for (size_t i = 0; i < rich_file.n; i++)
		for (int k = 0; k < 4; k++) {
			static const uint8_t flip[4] = {0x01, 0x80, 0xff, 0x10};
			struct doc *d;
			int why;

			memcpy(b.p, rich_file.p, rich_file.n);
			b.p[i] ^= flip[k];
			if (ase_import(b.p, b.n, "Layer {1}", "x", &d, &why) == 0) {
				bad += !saves(d);
				doc_free(d);
			}
		}
	CHECK(bad == 0, "and one with a byte changed opens or says no");
	free(b.p);
	free(rich_file.p);
}

int main(void) {
	test_indexed();
	test_true_color();
	test_gray();
	test_tilemap();
	test_directions();
	test_untagged();
	test_big_palette();
	test_refused();
	test_broken();
	return test_summary();
}
