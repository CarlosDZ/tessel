#include <stdlib.h>
#include <string.h>

#include "anim.c"
#include "doc.c"
#include "test.h"
#include "tile.c"
#include "undo.c"

static struct doc_color pal4[4] = {
    {{TTOA_FIXED, 0, 0, 0, 0, 0, 0}, ""},
    {{TTOA_FIXED, 255, 0, 0, 0, 0, 0}, ""},
    {{TTOA_FIXED, 255, 255, 0, 0, 0, 0}, ""},
    {{TTOA_NAMED, 255, 0, 0, 255, 0, 0}, "accent"},
};

static void test_tiles(void) {
	struct tclasses s = {0};
	uint8_t a[64] = {0}, b[64], c[64], v[64];
	struct tclass *ca, *cb, *cc;
	int ka, kb, kc, ok = 1;

	a[1] = 1;
	a[8] = 2;
	tile_orient(a, 1, b);
	CHECK(b[6] == 1 && b[15] == 2, "a horizontal flip mirrors the columns");
	tile_orient(a, 2, c);
	CHECK(c[57] == 1 && c[48] == 2, "a vertical flip mirrors the rows");
	tile_orient(b, 1, v);
	CHECK(!memcmp(v, a, 64), "two flips give the tile back");

	tclasses_get(&s, a, &ca, &ka);
	tclasses_get(&s, b, &cb, &kb);
	tile_orient(a, 3, c);
	tclasses_get(&s, c, &cc, &kc);
	CHECK(ca == cb && cb == cc && s.n == 1 && ca->refs == 3,
	      "a tile and its flips are one class");
	tile_orient(ca->px, ka, v);
	ok &= !memcmp(v, a, 64);
	tile_orient(ca->px, kb, v);
	ok &= !memcmp(v, b, 64);
	tile_orient(ca->px, kc, v);
	ok &= !memcmp(v, c, 64);
	CHECK(ok, "the orientation turns the class into each tile");
	tclasses_put(&s, ca);
	tclasses_put(&s, cb);
	CHECK(s.n == 1, "a class stays while it has uses");
	tclasses_put(&s, cc);
	CHECK(s.n == 0, "a class goes with its last use");

	{
		struct tclass *got[3000];
		int k, n = 0, okc = 1;

		srand(7);
		for (int i = 0; i < 3000; i++) {
			uint8_t t[64] = {0};

			t[rand() % 64] = (uint8_t)(1 + rand() % 3);
			t[rand() % 64] = (uint8_t)(1 + rand() % 3);
			tclasses_get(&s, t, &got[n++], &k);
		}
		for (int i = 0; i < 3000; i += 2)
			tclasses_put(&s, got[i]);
		for (int i = 1; i < 3000; i += 2) {
			struct tclass *again;

			tclasses_get(&s, got[i]->px, &again, &k);
			okc &= again == got[i] && k == 0;
			tclasses_put(&s, again);
		}
		for (int i = 1; i < 3000; i += 2)
			tclasses_put(&s, got[i]);
		CHECK(okc && s.n == 0, "3000 classes in and out of the table");
	}
	tclasses_free(&s);
}

static struct doc *mk(int w, int h) {
	struct doc *d;

	if (doc_new(&d, w, h, pal4, 4, "Line") < 0)
		abort();
	return d;
}

static void stroke(struct doc *d, int f, int l, int x, int y, int v) {
	doc_begin(d);
	doc_put(d, f, l, x, y, v);
	doc_end(d);
	doc_flush(d);
}

static void test_new(void) {
	struct doc *d;
	struct doc_color bad[2] = {pal4[1], pal4[1]};

	CHECK(doc_new(&d, 0, 8, pal4, 4, "a") == -2, "width 0 is refused");
	CHECK(doc_new(&d, 8, 2049, pal4, 4, "a") == -2, "height 2049 is refused");
	CHECK(doc_new(&d, 8, 8, bad, 2, "a") == -2,
	      "palette entry 0 must be transparent");
	CHECK(doc_new(&d, 8, 8, pal4, 4, "") == -2, "an empty layer name");
	CHECK(doc_new(&d, 8, 8, pal4, 4, "a\tb") == -2,
	      "a control character in a layer name");
	CHECK(doc_new(&d, 8, 8, pal4, 4, "Ñandú ✓") == 0 && d->cols == 1,
	      "a UTF-8 layer name");
	doc_free(d);
	CHECK(doc_label_ok("0123456789012345678901234567890123456789012345678901"
	                   "23456789012") &&
	          !doc_label_ok("01234567890123456789012345678901234567890123456789"
	                        "01234567890123"),
	      "layer names up to 63 bytes");
	CHECK(!doc_label_ok("\xc3\x28") && !doc_label_ok("\xed\xa0\x80") &&
	          !doc_label_ok("\xc2\x85"),
	      "broken UTF-8, surrogates and C1 controls are refused");
}

static void test_pixels(void) {
	struct doc *d = mk(20, 13);
	struct rect r;

	CHECK(d->cols == 3 && d->rows == 2 && doc_tiles(d) == 0,
	      "a new drawing has no tiles");
	CHECK(doc_put(d, 0, 0, 1, 1, 1) == -2, "a write needs an action");
	stroke(d, 0, 0, 1, 1, 1);
	CHECK(doc_get(d, 0, 0, 1, 1) == 1 && doc_pixel(d, 0, 1, 1) == 1,
	      "a pixel is written and merged");
	CHECK(doc_tiles(d) == 1, "one tile");
	CHECK(doc_take_dirty(d, 0, &r) && r.x == 1 && r.y == 1 && r.w == 1 &&
	          r.h == 1,
	      "the zone is the pixel");
	CHECK(!doc_take_dirty(d, 0, &r), "the zone is taken once");

	stroke(d, 0, 0, 9, 1, 1);
	CHECK(doc_tiles(d) == 1, "the same tile twice is one tile");
	stroke(d, 0, 0, 6, 9, 1);
	CHECK(doc_tiles(d) == 1, "a flipped copy is the same tile");
	stroke(d, 0, 0, 2, 2, 2);
	CHECK(doc_tiles(d) == 2, "a changed copy is a new tile");
	stroke(d, 0, 0, 2, 2, 0);
	CHECK(doc_tiles(d) == 1, "erasing it gives the tile back");
	doc_take_dirty(d, 0, &r);

	doc_begin(d);
	CHECK(doc_put(d, 0, 0, 20, 5, 1) == 0 && doc_put(d, 0, 0, 5, 13, 1) == 0 &&
	          doc_put(d, 0, 0, -1, 0, 1) == 0,
	      "writes outside the drawing are dropped");
	doc_end(d);
	CHECK(d->hist.n == 5, "a dropped write leaves no step");
	CHECK(d->cel[0][2] == NULL && d->cel[0][5] == NULL,
	      "the tiles past the edge stay empty");

	doc_begin(d);
	doc_put(d, 0, 0, 17, 0, 3);
	doc_put(d, 0, 0, 19, 12, 3);
	doc_end(d);
	doc_flush(d);
	CHECK(doc_take_dirty(d, 0, &r) && r.x == 17 && r.y == 0 && r.w == 3 &&
	          r.h == 13,
	      "the zone covers both writes");
	doc_free(d);
}

static void test_layers(void) {
	struct doc *d = mk(16, 8);

	stroke(d, 0, 0, 0, 0, 1);
	CHECK(doc_layer_add(d, 1, "Fill") == 0 && d->nlayers == 2 &&
	          !strcmp(d->layers[1].name, "Fill"),
	      "a layer is added below");
	stroke(d, 0, 1, 0, 0, 2);
	stroke(d, 0, 1, 1, 0, 2);
	CHECK(doc_pixel(d, 0, 0, 0) == 1 && doc_pixel(d, 0, 1, 0) == 2,
	      "the top layer covers the one below");
	doc_layer_flags(d, 0, DOC_HIDDEN);
	doc_flush(d);
	CHECK(doc_pixel(d, 0, 0, 0) == 2, "a hidden layer is left out");
	doc_layer_flags(d, 0, 0);
	doc_flush(d);
	CHECK(doc_pixel(d, 0, 0, 0) == 1, "and comes back");
	CHECK(doc_layer_move(d, 1, 0) == 0 && !strcmp(d->layers[0].name, "Fill") &&
	          doc_pixel(d, 0, 0, 0) == 2,
	      "moving a layer up changes the merge");
	CHECK(doc_undo(d) == 1 && doc_pixel(d, 0, 0, 0) == 1, "undo the move");
	CHECK(doc_layer_del(d, 0) == 0 && d->nlayers == 1 &&
	          doc_pixel(d, 0, 0, 0) == 2 && doc_pixel(d, 0, 1, 0) == 2,
	      "deleting the top layer");
	CHECK(doc_layer_del(d, 0) == -2, "the last layer stays");
	CHECK(doc_undo(d) == 1 && d->nlayers == 2 &&
	          !strcmp(d->layers[0].name, "Line") && doc_pixel(d, 0, 0, 0) == 1,
	      "undo the delete");
	CHECK(doc_layer_name(d, 1, "Base") == 0 && doc_undo(d) == 1 &&
	          !strcmp(d->layers[1].name, "Fill") && doc_redo(d) == 1 &&
	          !strcmp(d->layers[1].name, "Base"),
	      "renaming, undone and redone");
	CHECK(doc_layer_dup(d, 1, "Base 2") == 0 && d->nlayers == 3 &&
	          !strcmp(d->layers[1].name, "Base 2") &&
	          doc_get(d, 0, 1, 1, 0) == 2 && d->cel[1][0] == d->cel[2][0],
	      "a duplicate shares the tiles");
	stroke(d, 0, 1, 1, 0, 3);
	CHECK(doc_get(d, 0, 2, 1, 0) == 2 && d->cel[1][0] != d->cel[2][0],
	      "writing on the duplicate copies its tile");
	CHECK(doc_layer_merge(d, 0) == 0 && d->nlayers == 2 &&
	          doc_get(d, 0, 0, 0, 0) == 1 && doc_get(d, 0, 0, 1, 0) == 3 &&
	          !strcmp(d->layers[0].name, "Base 2"),
	      "merging down keeps the top pixels over the lower ones");
	CHECK(doc_undo(d) == 1 && d->nlayers == 3 && doc_get(d, 0, 0, 0, 0) == 1 &&
	          doc_get(d, 0, 1, 0, 0) == 2 && doc_get(d, 0, 1, 1, 0) == 3 &&
	          doc_get(d, 0, 0, 1, 0) == 0,
	      "undo the merge");
	doc_layer_flags(d, 2, DOC_LOCKED);
	CHECK(doc_layer_merge(d, 1) == -2, "no merge into a locked layer");
	CHECK(!doc_editable(d, 2) && doc_editable(d, 1), "a locked layer");
	CHECK(doc_layer_add(d, 0, "x\n") == -2 && doc_layer_add(d, 4, "x") == -2,
	      "bad names and places are refused");
	doc_free(d);
}

static void test_palette(void) {
	struct doc *d = mk(8, 8);
	struct doc_color red = {{TTOA_FIXED, 255, 200, 0, 0, 0, 0}, ""};
	struct doc_color bad = {{TTOA_NAMED, 255, 0, 0, 0, 0, 0}, "no space"};
	uint8_t bits[32];

	CHECK(doc_pal_set(d, 1, &red) == 0 && d->pal[1].c.r == 200,
	      "a palette entry changes");
	CHECK(doc_take_pal(d, bits) && bits[0] == 2, "and is reported");
	CHECK(doc_pal_set(d, 0, &red) == -2, "entry 0 stays transparent");
	CHECK(doc_pal_set(d, 2, &bad) == -2, "a theme name with a space");
	CHECK(doc_pal_add(d, &red) == 4 && d->npal == 5, "an entry is added");
	CHECK(doc_undo(d) == 1 && d->npal == 4, "undo the new entry");
	CHECK(doc_undo(d) == 1 && d->pal[1].c.r == 0, "undo the change");
	CHECK(doc_redo(d) == 1 && doc_redo(d) == 1 && d->npal == 5 &&
	          d->pal[4].c.r == 200,
	      "redo both");
	doc_free(d);
}

static void test_history(void) {
	struct doc *d = mk(8, 8);

	doc_history(d, 3);
	for (int i = 0; i < 5; i++)
		stroke(d, 0, 0, i, 0, 1);
	CHECK(d->hist.n == 3, "the history keeps its last steps");
	CHECK(doc_undo(d) == 1 && doc_undo(d) == 1 && doc_undo(d) == 1 &&
	          doc_undo(d) == 0,
	      "and undoes only them");
	CHECK(doc_get(d, 0, 0, 1, 0) == 1 && doc_get(d, 0, 0, 2, 0) == 0,
	      "the older steps stay done");
	stroke(d, 0, 0, 7, 7, 2);
	CHECK(d->hist.n == 1 && doc_redo(d) == 0, "a new step drops the redo");

	doc_begin(d);
	doc_put(d, 0, 0, 5, 5, 3);
	CHECK(doc_undo(d) == -2, "no undo during an action");
	doc_put(d, 0, 0, 5, 5, 0);
	doc_end(d);
	CHECK(d->hist.n == 1, "an action that changes nothing leaves no step");

	doc_begin(d);
	doc_put(d, 0, 0, 3, 3, 3);
	doc_revert(d);
	CHECK(doc_get(d, 0, 0, 3, 3) == 0 && d->act && d->act->n == 0,
	      "revert undoes the open action");
	doc_put(d, 0, 0, 4, 3, 3);
	doc_cancel(d);
	CHECK(doc_get(d, 0, 0, 4, 3) == 0 && !d->act, "cancel drops it");
	doc_free(d);
}

#define SW 20
#define SH 13
#define SF 3
#define SL 5
#define SN 400

struct model {
	int nl;
	int id[SL];
	uint8_t px[SL][SF][SH][SW];
};

static unsigned flags_of[SN + 1];
static int next_id;

static int brute_tiles(const struct model *m, int f0, uint8_t merged[SH][SW]) {
	static uint8_t seen[SF * 6][64];
	int n = 0;

	for (int f = 0; f < SF; f++)
		for (int cy = 0; cy < 2; cy++)
			for (int cx = 0; cx < 3; cx++) {
				uint8_t t[64] = {0}, v[4][64];
				int best = 0, any = 0, dup = 0;

				for (int y = 0; y < 8; y++)
					for (int x = 0; x < 8; x++) {
						int px = cx * 8 + x, py = cy * 8 + y;

						if (px >= SW || py >= SH)
							continue;
						for (int l = 0; l < m->nl; l++) {
							int c = m->px[l][f][py][px];

							if (flags_of[m->id[l]] & DOC_HIDDEN || !c)
								continue;
							t[y * 8 + x] = (uint8_t)c;
							break;
						}
						if (f == f0)
							merged[py][px] = t[y * 8 + x];
						any |= t[y * 8 + x];
					}
				if (!any)
					continue;
				for (int k = 0; k < 4; k++) {
					tile_orient(t, k, v[k]);
					if (memcmp(v[k], v[best], 64) < 0)
						best = k;
				}
				for (int i = 0; i < n && !dup; i++)
					dup = !memcmp(seen[i], v[best], 64);
				if (!dup)
					memcpy(seen[n++], v[best], 64);
			}
	return n;
}

static int same(const struct doc *d, const struct model *m) {
	uint8_t merged[SH][SW];

	if (d->nlayers != m->nl)
		return 0;
	for (int l = 0; l < m->nl; l++)
		if (d->layers[l].name[0] != 'a' + m->id[l] % 26 ||
		    d->layers[l].flags != flags_of[m->id[l]])
			return 0;
	for (int f = 0; f < SF; f++) {
		if (brute_tiles(m, f, merged) != doc_tiles(d) && f == 0)
			return 0;
		for (int y = 0; y < SH; y++)
			for (int x = 0; x < SW; x++) {
				if (doc_pixel(d, f, x, y) != merged[y][x])
					return 0;
				for (int l = 0; l < m->nl; l++)
					if (doc_get(d, f, l, x, y) != m->px[l][f][y][x])
						return 0;
			}
	}
	return 1;
}

static void test_random(void) {
	static struct model st[SN + 1];
	struct doc *d;
	int pos = 0, n = 0, base = 0, ok = 1, step;
	char name[2] = "a";

	if (doc_alloc(&d, SW, SH, 1, SF) < 0)
		abort();
	d->npal = 4;
	memcpy(d->pal, pal4, sizeof(pal4));
	strcpy(d->layers[0].name, "a");
	doc_history(d, 40);
	memset(st, 0, sizeof(st));
	st[0].nl = 1;
	st[0].id[0] = next_id++;
	srand(11);
	for (step = 0; step < SN && ok; step++) {
		struct model m = st[pos];
		int r = rand() % 20, changed = 1, rc = 0;

		if (r < 2) {
			if (doc_undo(d) == 1)
				pos--;
			changed = 0;
		} else if (r < 4) {
			if (doc_redo(d) == 1)
				pos++;
			changed = 0;
		} else if (r < 5) {
			int l = rand() % m.nl;

			flags_of[m.id[l]] ^= rand() % 2 ? DOC_HIDDEN : DOC_LOCKED;
			doc_layer_flags(d, l, flags_of[m.id[l]]);
			doc_flush(d);
			changed = 0;
		} else if (r < 6 && m.nl < SL) {
			int at = rand() % (m.nl + 1);

			memmove(&m.id[at + 1], &m.id[at],
			        (size_t)(m.nl - at) * sizeof(int));
			memmove(m.px[at + 1], m.px[at],
			        (size_t)(m.nl - at) * sizeof(m.px[0]));
			memset(m.px[at], 0, sizeof(m.px[0]));
			m.id[at] = next_id++;
			flags_of[m.id[at]] = 0;
			m.nl++;
			name[0] = (char)('a' + m.id[at] % 26);
			rc = doc_layer_add(d, at, name);
		} else if (r < 7 && m.nl < SL) {
			int l = rand() % m.nl;

			memmove(&m.id[l + 1], &m.id[l], (size_t)(m.nl - l) * sizeof(int));
			memmove(m.px[l + 1], m.px[l], (size_t)(m.nl - l) * sizeof(m.px[0]));
			m.id[l] = next_id++;
			flags_of[m.id[l]] = flags_of[m.id[l + 1]];
			m.nl++;
			name[0] = (char)('a' + m.id[l] % 26);
			rc = doc_layer_dup(d, l, name);
		} else if (r < 8 && m.nl > 1) {
			int l = rand() % m.nl;

			memmove(&m.id[l], &m.id[l + 1],
			        (size_t)(m.nl - l - 1) * sizeof(int));
			memmove(m.px[l], m.px[l + 1],
			        (size_t)(m.nl - l - 1) * sizeof(m.px[0]));
			m.nl--;
			rc = doc_layer_del(d, l);
		} else if (r < 9 && m.nl > 1) {
			int a = rand() % m.nl, b = rand() % m.nl, id = m.id[a];
			uint8_t tmp[SF][SH][SW];

			memcpy(tmp, m.px[a], sizeof(tmp));
			if (a < b) {
				memmove(&m.id[a], &m.id[a + 1], (size_t)(b - a) * sizeof(int));
				memmove(m.px[a], m.px[a + 1],
				        (size_t)(b - a) * sizeof(m.px[0]));
			} else {
				memmove(&m.id[b + 1], &m.id[b], (size_t)(a - b) * sizeof(int));
				memmove(m.px[b + 1], m.px[b],
				        (size_t)(a - b) * sizeof(m.px[0]));
			}
			m.id[b] = id;
			memcpy(m.px[b], tmp, sizeof(tmp));
			changed = a != b;
			rc = doc_layer_move(d, a, b);
		} else if (r < 10 && m.nl > 1) {
			int l = rand() % (m.nl - 1);

			if (flags_of[m.id[l + 1]] & DOC_LOCKED) {
				rc = doc_layer_merge(d, l) == -2 ? 0 : -9;
				changed = 0;
			} else {
				for (int f = 0; f < SF; f++)
					for (int y = 0; y < SH; y++)
						for (int x = 0; x < SW; x++)
							if (m.px[l][f][y][x])
								m.px[l + 1][f][y][x] = m.px[l][f][y][x];
				memmove(&m.id[l], &m.id[l + 1],
				        (size_t)(m.nl - l - 1) * sizeof(int));
				memmove(m.px[l], m.px[l + 1],
				        (size_t)(m.nl - l - 1) * sizeof(m.px[0]));
				m.nl--;
				rc = doc_layer_merge(d, l);
			}
		} else {
			int l = rand() % m.nl, f = rand() % SF, k = 1 + rand() % 12;

			doc_begin(d);
			for (int i = 0; i < k; i++) {
				int x = rand() % (SW + 2) - 1, y = rand() % (SH + 2) - 1;
				int v = rand() % 4;

				if (rand() % 3 == 0) {
					x = (rand() % 3) * 8 + rand() % 2;
					y = rand() % 2;
					v = 1;
				}
				doc_put(d, f, l, x, y, v);
				if (x >= 0 && y >= 0 && x < SW && y < SH)
					m.px[l][f][y][x] = (uint8_t)v;
			}
			doc_end(d);
			doc_flush(d);
			changed = memcmp(&m, &st[pos], sizeof(m)) != 0;
		}
		if (rc < 0) {
			ok = 0;
			break;
		}
		if (changed) {
			st[++pos] = m;
			n = pos;
			if (n - base > 40)
				base = n - 40;
		}
		if (pos < base)
			pos = base;
		ok &= same(d, &st[pos]);
		ok &= d->hist.pos == pos - base && d->hist.n <= 40;
		(void)n;
	}
	CHECK(ok, "400 random steps match a plain model, with undo and redo");
	if (!ok)
		printf("# failed at step %d\n", step);
	doc_free(d);
}

static void put1(struct doc *d, int x, int v) {
	doc_begin(d);
	doc_put(d, 0, 0, x, 0, v);
	doc_end(d);
}

static void test_version(void) {
	struct doc *d = mk(16, 8);
	uint32_t v0 = doc_version(d), v1;

	put1(d, 0, 1);
	v1 = doc_version(d);
	CHECK(v1 != v0, "a change gives a new version");
	doc_undo(d);
	CHECK(doc_version(d) == v0, "undo comes back to the old one");
	doc_redo(d);
	CHECK(doc_version(d) == v1, "and redo to the new one");
	doc_undo(d);
	put1(d, 1, 1);
	CHECK(doc_version(d) != v1 && doc_version(d) != v0,
	      "another change after undo is another version");
	doc_history(d, 2);
	put1(d, 2, 1);
	put1(d, 3, 1);
	doc_undo(d);
	doc_undo(d);
	CHECK(doc_version(d) != v0,
	      "the start of a trimmed history is not the version it began with");
	doc_free(d);
}

int main(void) {
	test_tiles();
	test_new();
	test_pixels();
	test_layers();
	test_palette();
	test_history();
	test_version();
	test_random();
	return test_summary();
}
