#include <stdlib.h>
#include <string.h>

#include "doc.c"
#include "project.c"
#include "test.h"
#include "tile.c"
#include "undo.c"

static char err[DOC_ERR];

static struct doc_color pal4[4] = {
    {{TTOA_FIXED, 0, 0, 0, 0, 0, 0}, ""},
    {{TTOA_FIXED, 255, 10, 20, 30, 0, 0}, ""},
    {{TTOA_TERMINAL, 255, 0, 0, 0, 0, 3}, ""},
    {{TTOA_NAMED, 255, 90, 100, 110, 0, 0}, "accent"},
};

static void put(struct doc *d, int f, int l, int x, int y, int v) {
	doc_begin(d);
	doc_put(d, f, l, x, y, v);
	doc_end(d);
	doc_flush(d);
}

static int same_doc(const struct doc *a, const struct doc *b) {
	if (a->w != b->w || a->h != b->h || a->npal != b->npal ||
	    a->nlayers != b->nlayers || a->nframes != b->nframes ||
	    a->nanims != b->nanims || a->nramps != b->nramps ||
	    a->nrefs != b->nrefs || memcmp(a->pal, b->pal, sizeof(a->pal)) ||
	    doc_tiles(a) != doc_tiles(b))
		return 0;
	for (int l = 0; l < a->nlayers; l++)
		if (strcmp(a->layers[l].name, b->layers[l].name) ||
		    a->layers[l].flags != b->layers[l].flags)
			return 0;
	for (int k = 0; k < a->nframes; k++) {
		const struct doc_frame *fa = &a->frames[k], *fb = &b->frames[k];

		if (fa->duration != fb->duration || fa->npal != fb->npal ||
		    (fa->npal &&
		     memcmp(fa->pal, fb->pal, (size_t)fa->npal * sizeof(*fa->pal))))
			return 0;
	}
	for (int n = 0; n < a->nanims; n++)
		if (memcmp(&a->anims[n], &b->anims[n], sizeof(a->anims[n])))
			return 0;
	for (int r = 0; r < a->nramps; r++)
		if (strcmp(a->ramps[r].name, b->ramps[r].name) ||
		    a->ramps[r].n != b->ramps[r].n ||
		    memcmp(a->ramps[r].entries, b->ramps[r].entries,
		           (size_t)a->ramps[r].n))
			return 0;
	for (int r = 0; r < a->nrefs; r++)
		if (strcmp(a->refs[r], b->refs[r]))
			return 0;
	for (int f = 0; f < a->nframes; f++)
		for (int y = 0; y < a->h; y++)
			for (int x = 0; x < a->w; x++) {
				if (doc_pixel(a, f, x, y) != doc_pixel(b, f, x, y))
					return 0;
				for (int l = 0; l < a->nlayers; l++)
					if (doc_get(a, f, l, x, y) != doc_get(b, f, l, x, y))
						return 0;
			}
	return 1;
}

static struct doc *animated(int w, int h, int nl) {
	struct doc *d;
	static const char *names[] = {"Line", "Fill", "Sketch", "Back"};

	if (doc_alloc(&d, w, h, nl, 4) < 0)
		abort();
	d->npal = 4;
	memcpy(d->pal, pal4, sizeof(pal4));
	for (int l = 0; l < nl; l++)
		strcpy(d->layers[l].name, names[l]);
	d->anims = calloc(2, sizeof(*d->anims));
	d->nanims = 2;
	d->anims[0] = (struct doc_anim){"blink", 0, 1, 1};
	d->anims[1] = (struct doc_anim){"walk", 1, 2, 2};
	for (int k = 1; k < 4; k++)
		d->frames[k].duration = 100 * k;
	d->frames[2].npal = 2;
	d->frames[2].pal = calloc(2, sizeof(*d->frames[2].pal));
	d->frames[2].pal[0] = (struct doc_palchg){1, pal4[3]};
	d->frames[2].pal[0].color.name[0] = 'b';
	d->frames[2].pal[1] = (struct doc_palchg){3, pal4[1]};
	d->ramps = calloc(1, sizeof(*d->ramps));
	d->nramps = 1;
	strcpy(d->ramps[0].name, "Skin");
	d->ramps[0].n = 3;
	d->ramps[0].entries = malloc(3);
	memcpy(d->ramps[0].entries, "\x01\x02\x03", 3);
	d->refs = calloc(2, sizeof(*d->refs));
	d->nrefs = 2;
	d->refs[0] = strdup("refs/cat.png");
	d->refs[1] = strdup("C:\\Users\\Ana\\gato.jpg");
	return d;
}

static void test_round_trip(void) {
	struct doc *d = animated(21, 10, 3), *e;
	void *a, *b;
	size_t na, nb;

	for (int f = 0; f < 4; f++)
		for (int i = 0; i < 30; i++)
			put(d, f, i % 3, (i * 7 + f) % 21, (i * 3) % 10, 1 + (i + f) % 3);
	put(d, 0, 0, 3, 3, 0);
	doc_layer_flags(d, 2, DOC_HIDDEN | DOC_LOCKED);
	CHECK(project_save(d, &a, &na, err) == 0, "a drawing is saved");
	CHECK(project_load(a, na, &e, err) == 0, "and opened again");
	CHECK(same_doc(d, e), "with the same layers, frames, palette and pixels");
	CHECK(project_save(e, &b, &nb, err) == 0 && na == nb && !memcmp(a, b, na),
	      "saving it again gives the same bytes");
	CHECK(e->hist.n == 0 && e->sel.on == 0, "an opened drawing has no history");
	free(a);
	free(b);
	doc_free(e);
	doc_free(d);
}

static void test_open(void) {
	static const struct ttoa_color pal[3] = {{0},
	                                         {TTOA_FIXED, 255, 1, 2, 3, 0, 0},
	                                         {TTOA_NAMED, 255, 4, 5, 6, 0, 0}};
	static const char names[] = "ice";
	static const char text[] = "Top\0Bottom\0";
	struct ttoap_layer layers[2] = {{0, DOC_LOCKED}, {4, 0}};
	struct ttoap_frame frames[1] = {{0, 0, 0}};
	uint32_t cels[2] = {1, 1};
	uint32_t maps[2] = {1 | TTOAP_CELL_HFLIP, 2};
	uint8_t tiles[2][64] = {{0}};
	struct ttoap p = {0};
	struct doc *d;
	uint8_t buf[1024] __attribute__((aligned(8)));
	size_t n;

	tiles[0][0] = 1;
	tiles[0][63] = 2;
	tiles[1][6] = 2;
	p.width = 10;
	p.height = 8;
	p.npal = 3;
	p.nlayers = 2;
	p.nframes = 1;
	p.nmaps = 1;
	p.ntiles = 2;
	p.names_len = sizeof(names);
	p.text_len = sizeof(text) - 1;
	p.palette = pal;
	p.layers = layers;
	p.frames = frames;
	p.cels = cels;
	p.maps = maps;
	p.tiles = tiles[0];
	p.names = names;
	p.text = text;
	n = ttoap_size(&p);
	if (n > sizeof(buf) || ttoap_write(&p, buf, n) < 0) {
		printf("# %zu bytes: %s\n", n, p.err);
		abort();
	}
	CHECK(project_load(buf, n, &d, err) == 0, "a hand-made .toap opens");
	CHECK(!strcmp(d->layers[0].name, "Top") &&
	          d->layers[0].flags == DOC_LOCKED &&
	          !strcmp(d->layers[1].name, "Bottom"),
	      "layer names and flags");
	CHECK(d->pal[2].c.kind == TTOA_NAMED && !strcmp(d->pal[2].name, "ice") &&
	          d->pal[2].c.ref == 0 && d->pal[2].c.r == 4,
	      "a theme color keeps its name and fallback");
	CHECK(doc_get(d, 0, 0, 7, 0) == 1 && doc_get(d, 0, 0, 0, 7) == 2 &&
	          doc_get(d, 0, 0, 0, 0) == 0,
	      "a flipped cell is turned around");
	CHECK(doc_cel(d, 0, 0)[0] == doc_cel(d, 0, 1)[0],
	      "a shared map shares its tiles");
	CHECK(doc_cel(d, 0, 0)[1] == NULL,
	      "a tile with pixels only past the edge is empty");
	CHECK(doc_tiles(d) == 1, "the tile counter of an opened drawing");
	doc_free(d);

	buf[0] ^= 1;
	CHECK(project_load(buf, n, &d, err) == -2 && d == NULL && err[0],
	      "a broken file is refused");
	CHECK(project_load(buf, 20, &d, err) == -2 &&
	          !strcmp(err, "file too short"),
	      "with the reason from libtoa");
}

static int built_tiles(const struct doc *d) {
	struct ttoa t;
	void *toa;
	size_t n;
	int got;

	if (project_build(d, &toa, &n, err) < 0)
		return -1;
	got = ttoa_open(toa, n, &t) < 0 ? -2 : t.ntiles;
	free(toa);
	return got;
}

static void test_counter(void) {
	struct doc *d = animated(27, 19, 4);
	int ok = 1, step;

	srand(5);
	for (step = 0; step < 300 && ok; step++) {
		int r = rand() % 10, f = rand() % 4, l = rand() % 4;

		if (r == 0) {
			doc_layer_flags(d, l, d->layers[l].flags ^ DOC_HIDDEN);
		} else if (r == 1) {
			doc_undo(d);
		} else {
			doc_begin(d);
			for (int i = 0; i < 1 + rand() % 6; i++) {
				int x = rand() % 27, y = rand() % 19;

				if (rand() % 2) {
					x = rand() % 4 * 8 + 2;
					y = rand() % 3 * 8 + (rand() % 2) * 5;
				}
				doc_put(d, f, l, x, y, rand() % 4);
			}
			doc_end(d);
			doc_flush(d);
		}
		ok &= built_tiles(d) == doc_tiles(d);
	}
	CHECK(ok, "the tile counter matches the built .toa after 300 random steps");
	if (!ok)
		printf("# step %d: counter %d, built %d\n", step, doc_tiles(d),
		       built_tiles(d));
	doc_free(d);
}

static void test_errors(void) {
	struct doc *d;
	void *buf;
	size_t n;

	if (doc_alloc(&d, 8, 8, 1, 2) < 0)
		abort();
	d->npal = 2;
	memcpy(d->pal, pal4, 2 * sizeof(*pal4));
	strcpy(d->layers[0].name, "a");
	d->frames[1].duration = 10;
	CHECK(project_save(d, &buf, &n, err) == -2 && buf == NULL &&
	          !strcmp(err, "frames outside the animations"),
	      "a frame outside the animations is refused when saving");
	doc_free(d);
}

int main(void) {
	test_round_trip();
	test_open();
	test_counter();
	test_errors();
	return test_summary();
}
