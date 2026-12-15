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
	          change_is(&d->frames[5], 0, 1, &pal4[3]) &&
	          change_is(&d->frames[5], 1, 3, &pal4[1]),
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

static void mark(struct doc *d, int f, int x) {
	doc_begin(d);
	doc_put(d, f, 0, x, 7, 1);
	doc_end(d);
	doc_flush(d);
}

static int marked(const struct doc *d, int f) {
	for (int x = 0; x < W; x++)
		if (doc_get(d, f, 0, x, 7))
			return x;
	return -1;
}

static int order_is(const struct doc *d, const char *marks) {
	int n = (int)strlen(marks);

	if (d->nframes != n + 1)
		return 0;
	for (int i = 0; i < n; i++)
		if (marked(d, i + 1) != marks[i] - 'a')
			return 0;
	return 1;
}

static struct doc *two_anims(void) {
	struct doc *d = setup(art);

	doc_anim_add(d, 0, "walk");
	doc_frames_copy(d, 0, 1, 0, 1);
	doc_frames_copy(d, 0, 1, 0, 2);
	doc_anim_add(d, 1, "jump");
	doc_frames_copy(d, 0, 1, 1, 1);
	for (int f = 1; f <= 5; f++)
		mark(d, f, f - 1);
	return d;
}

static void test_anims(void) {
	struct doc *d = setup(art);
	int steps, tiles = doc_tiles(d);

	CHECK(doc_anim_add(d, 0, "walk") == 0 && d->nanims == 1 &&
	          d->nframes == 2 && d->frames[1].duration == DOC_FRAME_MS &&
	          d->anims[0].loop && same_pixels(d, 0, 1) && doc_tiles(d) == tiles,
	      "a new animation starts with a copy of the base");
	CHECK(doc_anim_add(d, 2, "x") == -2 && doc_anim_add(d, 0, "walk") == -2 &&
	          doc_anim_add(d, 0, "no way") == -2,
	      "a bad place or name is refused");
	CHECK(doc_anim_add(d, 0, "idle") == 0 &&
	          !strcmp(d->anims[0].name, "idle") && d->anims[1].first == 2,
	      "an animation goes in before another one");
	doc_free(d);

	d = two_anims();
	CHECK(order_is(d, "abcde") && d->anims[0].n == 3 && d->anims[1].first == 4,
	      "two animations, with frames marked a to e");
	steps = d->hist.n;
	CHECK(doc_anim_move(d, 0, 1) == 0 && order_is(d, "deabc") &&
	          !strcmp(d->anims[0].name, "jump") && d->anims[1].first == 3 &&
	          consistent(d),
	      "moving an animation carries its frames");
	CHECK(doc_undo(d) == 1 && order_is(d, "abcde") && consistent(d),
	      "and undo brings it back");
	CHECK(doc_anim_dup(d, 0, "run") == 1 && order_is(d, "abcabcde") &&
	          !strcmp(d->anims[1].name, "run") && d->anims[2].first == 7 &&
	          consistent(d),
	      "a duplicate goes after its animation");
	CHECK(doc_anim_del(d, 0) == 0 && order_is(d, "abcde") &&
	          !strcmp(d->anims[0].name, "run"),
	      "an animation is deleted");
	CHECK(doc_undo(d) == 1 && doc_undo(d) == 1 && order_is(d, "abcde") &&
	          d->hist.n == steps + 2 && consistent(d),
	      "undo brings it back");
	CHECK(doc_anim_set(d, 1, "hop", 0) == 0 &&
	          !strcmp(d->anims[1].name, "hop") && !d->anims[1].loop &&
	          doc_anim_set(d, 1, "walk", 0) == -2 &&
	          doc_anim_set(d, 1, "hop", 0) == 0 && d->hist.pos == steps + 1,
	      "an animation is renamed and stops looping, in one step");
	CHECK(doc_undo(d) == 1 && !strcmp(d->anims[1].name, "jump") &&
	          d->anims[1].loop,
	      "undo the rename");
	doc_free(d);
}

static void test_frames(void) {
	struct doc *d = two_anims();
	int ok;

	CHECK(doc_frames_copy(d, 4, 2, 0, 1) == 0 && order_is(d, "adebcde") &&
	          d->anims[0].n == 5 && d->anims[1].first == 6 && consistent(d),
	      "frames are copied from another animation");
	CHECK(doc_frames_copy(d, 0, 1, 1, 2) == 0 && marked(d, 8) == -1 &&
	          d->frames[8].duration == DOC_FRAME_MS && d->anims[1].n == 3,
	      "the base is copied as a new frame");
	CHECK(doc_frames_copy(d, 8, 2, 1, 0) == -2 &&
	          doc_frames_copy(d, 1, 1, 1, 4) == -2 &&
	          doc_frames_copy(d, 1, 0, 1, 0) == -2,
	      "a range or place out of the drawing is refused");
	CHECK(doc_frame_move(d, 0, 0, 3) == 0 && marked(d, 4) == 0 &&
	          marked(d, 1) == 3 && marked(d, 2) == 4 && consistent(d),
	      "a frame moves inside its animation");
	CHECK(doc_frames_del(d, 0, 1, 2) == 0 && d->anims[0].n == 3 &&
	          marked(d, 1) == 3 && marked(d, 2) == 0 && consistent(d),
	      "frames are deleted");
	CHECK(doc_frames_del(d, 1, 0, 3) == -2, "an animation keeps one frame");
	for (int i = 0; i < 4; i++)
		doc_undo(d);
	CHECK(order_is(d, "abcde") && d->anims[1].n == 2 && consistent(d),
	      "undo brings every frame back where it was");
	CHECK(doc_frames_ms(d, 1, 3, 40) == 0 && d->frames[1].duration == 40 &&
	          d->frames[3].duration == 40 && d->frames[4].duration == 100,
	      "the time of several frames changes at once");
	CHECK(doc_frames_ms(d, 0, 1, 40) == -2 && doc_frames_ms(d, 1, 1, 0) == -2,
	      "the base has no time, and a frame takes at least 1 ms");
	ok = doc_undo(d) == 1 && d->frames[1].duration == 100 &&
	     d->frames[3].duration == 100;
	CHECK(ok, "and is undone in one step");
	doc_free(d);
}

static void test_frame_colors(void) {
	struct doc *d = two_anims();
	struct doc_color pal[4], green = {{TTOA_FIXED, 255, 0, 200, 0, 0, 0}, ""};
	int steps = d->hist.pos;

	CHECK(doc_frame_color(d, 2, 3, &pal4[1]) == 0 &&
	          doc_frame_color(d, 2, 1, &pal4[2]) == 0 &&
	          d->frames[2].npal == 2 && d->frames[2].pal[0].entry == 1 &&
	          d->frames[2].pal[1].entry == 3,
	      "a color changes in one frame, kept in order");
	doc_frame_palette(d, 2, pal);
	CHECK(doc_color_same(&pal[1], &pal4[2]) &&
	          doc_color_same(&pal[2], &pal4[2]) &&
	          doc_color_same(&pal[3], &pal4[1]),
	      "the palette of that frame");
	doc_frame_palette(d, 1, pal);
	CHECK(doc_color_same(&pal[1], &pal4[1]), "the others keep the base");
	CHECK(doc_frame_color(d, 0, 1, &pal4[2]) == -2 &&
	          doc_frame_color(d, 2, 0, &pal4[2]) == -2 &&
	          doc_frame_color(d, 2, 1, &pal4[2]) == 0 &&
	          d->hist.pos == steps + 2,
	      "not in the base nor in entry 0, and the same color is no step");
	CHECK(doc_frame_color(d, 2, 3, NULL) == 0 && d->frames[2].npal == 1,
	      "a frame goes back to the base color");
	CHECK(doc_pal_set(d, 2, &green) == 0 &&
	          doc_color_same(&d->frames[2].pal[0].color, &green),
	      "changing a color of the palette changes it in the frames too");
	CHECK(doc_undo(d) == 1 &&
	          doc_color_same(&d->frames[2].pal[0].color, &pal4[2]) &&
	          doc_undo(d) == 1 && d->frames[2].npal == 2 &&
	          d->frames[2].pal[1].entry == 3,
	      "undo puts both back");
	doc_free(d);
}

static void test_playback(void) {
	struct doc *d = two_anims();

	doc_frames_ms(d, 1, 3, 50);
	doc_anim_set(d, 1, "jump", 0);
	CHECK(doc_anim_at(d, 0, 0) == 1 && doc_anim_at(d, 0, 49) == 1 &&
	          doc_anim_at(d, 0, 50) == 2 && doc_anim_at(d, 0, 149) == 3 &&
	          doc_anim_at(d, 0, 150) == 1 && doc_anim_at(d, 0, 1000100) == 2,
	      "a looping animation comes round again");
	CHECK(doc_anim_at(d, 1, 99) == 4 && doc_anim_at(d, 1, 100) == 5 &&
	          doc_anim_at(d, 1, 5000) == 5 && doc_anim_at(d, 7, 0) == 0,
	      "one that does not loop stays on its last frame");
	doc_free(d);
}

int main(void) {
	test_ramps();
	test_cycle();
	test_cycle_same_colors();
	test_cycle_saved();
	test_middle();
	test_anims();
	test_frames();
	test_frame_colors();
	test_playback();
	return test_summary();
}
