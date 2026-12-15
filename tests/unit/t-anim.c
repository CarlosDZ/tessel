#include <stdlib.h>
#include <string.h>

#include "anim.c"
#include "doc.c"
#include "paint.c"
#include "project.c"
#include "select.c"
#include "test.h"
#include "tile.c"
#include "tool.c"
#include "undo.c"

#include "canvas.h"

static const char *const art[H] = {"123.............", ".........3......", 0};

static struct doc *plain(void) {
	struct doc *d;

	if (doc_new(&d, W, H, pal4, 4, "Line") < 0)
		abort();
	return d;
}

static int ramp_is(const struct doc *d, int i, const char *name, int n,
                   const char *entries) {
	return i < d->nramps && !strcmp(d->ramps[i].name, name) &&
	       d->ramps[i].n == n &&
	       !memcmp(d->ramps[i].entries, entries, (size_t)n);
}

static void test_ramps(void) {
	struct doc *d = plain();
	struct doc_ramp warm = {"Warm", 3, {1, 2, 3}}, odd = {"Odd", 2, {3, 1}};
	struct doc_ramp bad[] = {{"Zero", 2, {0, 1}},
	                         {"Out", 1, {4}},
	                         {"Twice", 2, {1, 1}},
	                         {"", 1, {1}},
	                         {"Empty", 0, {0}}};
	int refused = 1;

	CHECK(doc_ramp_set(d, 0, &warm) == 0 && ramp_is(d, 0, "Warm", 3, "\1\2\3"),
	      "a ramp is added");
	for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++)
		refused &= doc_ramp_set(d, 0, &bad[i]) == -2;
	CHECK(refused && doc_ramp_set(d, 2, &odd) == -2 && doc_ramp_del(d, 1) == -2,
	      "bad ramps and places are refused");
	CHECK(doc_ramp_set(d, 1, &odd) == 0 && ramp_is(d, 1, "Odd", 2, "\3\1"),
	      "a second one goes after it");
	CHECK(doc_ramp_set(d, 0, &odd) == 0 && ramp_is(d, 0, "Odd", 2, "\3\1") &&
	          d->hist.n == 3,
	      "a ramp is changed");
	CHECK(doc_ramp_set(d, 0, &odd) == 0 && d->hist.n == 3,
	      "the same ramp again leaves no step");
	CHECK(doc_ramp_find(d, 0, 1) == 1 && doc_ramp_find(d, 0, 2) == -1 &&
	          doc_ramp_find(d, 5, 1) == -1,
	      "a color is found in a ramp");
	CHECK(doc_ramp_del(d, 0) == 0 && d->nramps == 1 &&
	          ramp_is(d, 0, "Odd", 2, "\3\1"),
	      "a ramp is deleted");
	CHECK(doc_undo(d) == 1 && d->nramps == 2 &&
	          ramp_is(d, 0, "Odd", 2, "\3\1") && doc_undo(d) == 1 &&
	          ramp_is(d, 0, "Warm", 3, "\1\2\3") && doc_undo(d) == 1 &&
	          doc_undo(d) == 1 && d->nramps == 0,
	      "undo brings them back in order");
	CHECK(doc_redo(d) == 1 && doc_redo(d) == 1 && doc_redo(d) == 1 &&
	          doc_redo(d) == 1 && d->nramps == 1 &&
	          ramp_is(d, 0, "Odd", 2, "\3\1"),
	      "and redo takes them away again");
	doc_free(d);
}

static int same_pixels(const struct doc *d, int f, int g) {
	for (int y = 0; y < H; y++)
		for (int x = 0; x < W; x++)
			if (doc_pixel(d, f, x, y) != doc_pixel(d, g, x, y))
				return 0;
	return 1;
}

static int change_is(const struct doc_frame *f, int i, int entry,
                     const struct doc_color *c) {
	return i < f->npal && f->pal[i].entry == entry &&
	       !memcmp(&f->pal[i].color.c, &c->c, sizeof(c->c));
}

static void test_cycle(void) {
	struct doc *d = setup(art);
	struct ed e;
	int tiles = doc_tiles(d), ok = 1;

	ed_init(&e, d);
	CHECK(ed_cycle(&e, 0, 1, 80, "glow") == 0 && d->nanims == 1 &&
	          d->nframes == 4 && d->anims[0].first == 1 && d->anims[0].n == 3 &&
	          d->anims[0].loop && !strcmp(d->anims[0].name, "glow"),
	      "a cycle makes an animation with a frame per color");
	for (int f = 1; f < 4; f++)
		ok &= same_pixels(d, 0, f) && d->frames[f].duration == 80;
	CHECK(ok && doc_tiles(d) == tiles && consistent(d),
	      "its frames are the base, and add no tiles");
	CHECK(d->frames[1].npal == 0 && d->frames[2].npal == 3 &&
	          change_is(&d->frames[2], 0, 1, &pal4[3]) &&
	          change_is(&d->frames[2], 1, 2, &pal4[1]) &&
	          change_is(&d->frames[2], 2, 3, &pal4[2]) &&
	          change_is(&d->frames[3], 0, 1, &pal4[2]) &&
	          change_is(&d->frames[3], 1, 2, &pal4[3]) &&
	          change_is(&d->frames[3], 2, 3, &pal4[1]),
	      "each step moves the colors one place up the ramp");
	CHECK(ed_cycle(&e, 1, -1, 50, "blink") == 1 && d->nframes == 6 &&
	          d->anims[1].first == 4 && d->frames[5].npal == 2 &&
	          change_is(&d->frames[5], 0, 3, &pal4[1]) &&
	          change_is(&d->frames[5], 1, 1, &pal4[3]),
	      "a second one goes after the first");
	CHECK(ed_cycle(&e, 0, 1, 80, "glow") == -2 &&
	          ed_cycle(&e, 0, 1, 80, "a b") == -2 &&
	          ed_cycle(&e, 0, 0, 80, "x") == -2 &&
	          ed_cycle(&e, 0, 1, 0, "x") == -2 &&
	          ed_cycle(&e, 0, 1, 70000, "x") == -2 &&
	          ed_cycle(&e, 2, 1, 80, "x") == -2 && d->nanims == 2,
	      "a taken name, a bad name, direction, time or ramp are refused");
	ed_frame(&e, 5);
	CHECK(ed_undo(&e) == 1 && d->nanims == 1 && d->nframes == 4 &&
	          e.frame == 3 && consistent(d),
	      "undo takes the animation away and the editor leaves its frame");
	CHECK(ed_undo(&e) == 1 && d->nanims == 0 && d->nframes == 1 &&
	          e.frame == 0 && doc_tiles(d) == tiles,
	      "and the first one");
	CHECK(ed_redo(&e) == 1 && ed_redo(&e) == 1 && d->nframes == 6 &&
	          d->frames[5].npal == 2 && consistent(d),
	      "redo brings both back");
	ed_free(&e);
	doc_free(d);
}

static void test_cycle_same_colors(void) {
	struct doc_color pal[4] = {pal4[0], pal4[1], pal4[2], pal4[2]};
	struct doc_ramp r = {"Two", 3, {1, 2, 3}};
	struct doc *d;

	if (doc_new(&d, W, H, pal, 4, "Line") < 0)
		abort();
	CHECK(doc_ramp_set(d, 0, &r) == 0 &&
	          doc_anim_cycle(d, 0, 1, 10, "c") == 0 && d->frames[2].npal == 2 &&
	          d->frames[2].pal[0].entry == 1 && d->frames[2].pal[1].entry == 2,
	      "a step keeps only the colors that change");
	CHECK(doc_ramp_set(d, 1, &(struct doc_ramp){"One", 1, {1}}) == 0 &&
	          doc_anim_cycle(d, 1, 1, 10, "d") == -2,
	      "a ramp of one color does not cycle");
	doc_free(d);
}

static void test_cycle_saved(void) {
	struct doc *d = setup(art), *back;
	char err[DOC_ERR];
	void *buf, *again, *toa;
	size_t len, len2, toa_len;

	doc_anim_cycle(d, 0, 1, 80, "glow");
	CHECK(project_save(d, &buf, &len, err) == 0 &&
	          project_load(buf, len, &back, err) == 0 &&
	          project_save(back, &again, &len2, err) == 0 && len == len2 &&
	          !memcmp(buf, again, len),
	      "a cycle is saved and opened again as it was");
	CHECK(back->nanims == 1 && back->nframes == 4 &&
	          back->frames[2].npal == 3 && back->nramps == 2,
	      "with its frames, colors and ramps");
	CHECK(project_build(d, &toa, &toa_len, err) == 0, "and it builds a .toa");
	free(buf);
	free(again);
	free(toa);
	doc_free(back);
	doc_free(d);
}

static void test_middle(void) {
	struct doc *d = setup(art);
	struct astash *s;
	int ok;

	doc_anim_cycle(d, 0, 1, 80, "glow");
	doc_anim_cycle(d, 1, 1, 80, "blink");
	doc_begin(d);
	doc_put(d, 2, 0, 15, 7, 2);
	doc_put(d, 5, 0, 8, 0, 1);
	doc_end(d);
	s = astash_new(3, d->nlayers, d->ncells);
	doc_remove_anim(d, 0, s);
	doc_flush(d);
	ok = d->nanims == 1 && d->nframes == 3 && d->anims[0].first == 1 &&
	     !strcmp(d->anims[0].name, "blink") && doc_pixel(d, 2, 8, 0) == 1 &&
	     doc_pixel(d, 2, 15, 7) == 0 && consistent(d);
	CHECK(ok, "an animation leaves from the middle with its pending cells");
	doc_begin(d);
	doc_put(d, 2, 0, 9, 0, 3);
	doc_end(d);
	doc_insert_anim(d, 0, s);
	doc_flush(d);
	ok = d->nanims == 2 && d->nframes == 6 && d->anims[1].first == 4 &&
	     doc_pixel(d, 2, 15, 7) == 2 && doc_pixel(d, 5, 8, 0) == 1 &&
	     doc_pixel(d, 5, 9, 0) == 3 && consistent(d);
	CHECK(ok, "and comes back before the other one");
	astash_free(s);
	doc_free(d);
}

int main(void) {
	test_ramps();
	test_cycle();
	test_cycle_same_colors();
	test_cycle_saved();
	test_middle();
	return test_summary();
}
