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

struct tcase {
	const char *desc;
	enum tool tool;
	int size, round, filled, tilemode;
	const char *events;
	const char *before[H];
	const char *after[H];
};

static const struct tcase cases[] = {
    {"a click with the pencil",
     TOOL_PENCIL,
     1,
     0,
     0,
     0,
     "d2,2 u2,2",
     {0},
     {"................", "................", "..1.............",
      "................", "................", "................",
      "................", "................"}},
    {"a pencil drag joins the points",
     TOOL_PENCIL,
     1,
     0,
     0,
     0,
     "d0,0 m5,2 u5,2",
     {0},
     {"11..............", "..11............", "....11..........",
      "................", "................", "................",
      "................", "................"}},
    {"the right button paints the second color",
     TOOL_PENCIL,
     1,
     0,
     0,
     0,
     "dr3,3 ur3,3",
     {0},
     {"................", "................", "................",
      "...2............", "................", "................",
      "................", "................"}},
    {"the left button ignores a right release",
     TOOL_PENCIL,
     1,
     0,
     0,
     0,
     "d1,1 ur1,1 m4,1 u4,1",
     {0},
     {"................", ".1111...........", "................",
      "................", "................", "................",
      "................", "................"}},
    {"a square brush of 3",
     TOOL_PENCIL,
     3,
     0,
     0,
     0,
     "d5,4 u5,4",
     {0},
     {"................", "................", "................",
      "....111.........", "....111.........", "....111.........",
      "................", "................"}},
    {"a round brush of 3",
     TOOL_PENCIL,
     3,
     1,
     0,
     0,
     "d5,4 u5,4",
     {0},
     {"................", "................", "................",
      ".....1..........", "....111.........", ".....1..........",
      "................", "................"}},
    {"a round brush of 5",
     TOOL_PENCIL,
     5,
     1,
     0,
     0,
     "d5,3 u5,3",
     {0},
     {"................", "....111.........", "...11111........",
      "...11111........", "...11111........", "....111.........",
      "................", "................"}},
    {"a brush of 2 grows right and down",
     TOOL_PENCIL,
     2,
     0,
     0,
     0,
     "d15,7 u15,7",
     {0},
     {"................", "................", "................",
      "................", "................", "................",
      "................", "...............1"}},
    {"the eraser clears with either button",
     TOOL_ERASER,
     1,
     0,
     0,
     0,
     "dr0,1 m3,1 ur3,1",
     {"2222............", "2222............", "2222............", 0},
     {"2222............", "................", "2222............",
      "................", "................", "................",
      "................", "................"}},
    {"a line keeps only its last position",
     TOOL_LINE,
     1,
     0,
     0,
     0,
     "d0,0 m7,7 m3,0 u3,0",
     {0},
     {"1111............", "................", "................",
      "................", "................", "................",
      "................", "................"}},
    {"shift turns a flat line horizontal",
     TOOL_LINE,
     1,
     0,
     0,
     0,
     "d1,1 m!8,3 u!8,3",
     {0},
     {"................", ".11111111.......", "................",
      "................", "................", "................",
      "................", "................"}},
    {"shift turns a steep line diagonal",
     TOOL_LINE,
     1,
     0,
     0,
     0,
     "d1,1 m!5,4 u!5,4",
     {0},
     {"................", ".1..............", "..1.............",
      "...1............", "....1...........", ".....1..........",
      "................", "................"}},
    {"a rectangle drawn backwards",
     TOOL_RECT,
     1,
     0,
     0,
     0,
     "d6,4 u1,1",
     {0},
     {"................", ".111111.........", ".1....1.........",
      ".1....1.........", ".111111.........", "................",
      "................", "................"}},
    {"a filled rectangle",
     TOOL_RECT,
     1,
     0,
     1,
     0,
     "dr2,1 ur4,2",
     {0},
     {"................", "..222...........", "..222...........",
      "................", "................", "................",
      "................", "................"}},
    {"shift makes a square",
     TOOL_RECT,
     1,
     0,
     0,
     0,
     "d1,1 m!3,6 u!3,6",
     {0},
     {"................", ".111111.........", ".1....1.........",
      ".1....1.........", ".1....1.........", ".1....1.........",
      ".111111.........", "................"}},
    {"an ellipse",
     TOOL_ELLIPSE,
     1,
     0,
     0,
     0,
     "d0,0 u9,5",
     {0},
     {"..111111........", ".1......1.......", "1........1......",
      "1........1......", ".1......1.......", "..111111........",
      "................", "................"}},
    {"a filled ellipse",
     TOOL_ELLIPSE,
     1,
     0,
     1,
     0,
     "d0,0 u9,5",
     {0},
     {"..111111........", ".11111111.......", "1111111111......",
      "1111111111......", ".11111111.......", "..111111........",
      "................", "................"}},
    {"a one-pixel-wide ellipse is a line",
     TOOL_ELLIPSE,
     1,
     0,
     0,
     0,
     "d4,1 u4,6",
     {0},
     {"................", "....1...........", "....1...........",
      "....1...........", "....1...........", "....1...........",
      "....1...........", "................"}},
    {"the bucket fills the inside",
     TOOL_FILL,
     1,
     0,
     0,
     0,
     "d3,2 u3,2",
     {"................", ".11111..........", ".1...1..........",
      ".1...1..........", ".11111..........", 0},
     {"................", ".11111..........", ".11111..........",
      ".11111..........", ".11111..........", "................",
      "................", "................"}},
    {"the bucket does not leak through a corner",
     TOOL_FILL,
     1,
     0,
     0,
     0,
     "dr0,0 ur0,0",
     {".1..............", "1...............", 0},
     {"21..............", "1...............", "................",
      "................", "................", "................",
      "................", "................"}},
    {"the bucket fills the outside",
     TOOL_FILL,
     1,
     0,
     0,
     0,
     "dr0,0 ur0,0",
     {"................", ".333............", ".3.3............",
      ".333............", 0},
     {"2222222222222222", "2333222222222222", "23.3222222222222",
      "2333222222222222", "2222222222222222", "2222222222222222",
      "2222222222222222", "2222222222222222"}},
    {"replace changes a color everywhere",
     TOOL_REPLACE,
     1,
     0,
     0,
     0,
     "dr1,0 ur1,0",
     {"31..1...........", "...........1....", 0},
     {"32..2...........", "...........2....", "................",
      "................", "................", "................",
      "................", "................"}},
    {"replace on an empty pixel does nothing",
     TOOL_REPLACE,
     1,
     0,
     0,
     0,
     "d5,5 u5,5",
     {"31..............", 0},
     {"31..............", "................", "................",
      "................", "................", "................",
      "................", "................"}},
    {"moving a selection carries its pixels",
     TOOL_SELECT,
     1,
     0,
     0,
     0,
     "d1,1 m2,2 u2,2 d1,1 m6,3 u6,3",
     {"................", ".12.............", ".33.............", 0},
     {"................", "................", "................",
      "......12........", "......33........", "................",
      "................", "................"}},
    {"a moved selection covers, and uncovers when it goes on",
     TOOL_SELECT,
     1,
     0,
     0,
     0,
     "d0,0 m1,0 u1,0 d0,0 m3,0 u3,0 d3,0 m6,1 u6,1",
     {"12.3............", 0},
     {"...3............", "......12........", "................",
      "................", "................", "................",
      "................", "................"}},
    {"transparent pixels of a selection do not cover",
     TOOL_SELECT,
     1,
     0,
     0,
     0,
     "d0,0 m1,0 u1,0 d0,0 m2,0 u2,0",
     {"1.33............", 0},
     {"..13............", "................", "................",
      "................", "................", "................",
      "................", "................"}},
    {"tile mode paints every copy, the flipped one in mirror",
     TOOL_PENCIL,
     1,
     0,
     0,
     1,
     "d1,1 u1,1",
     {"3..............3", 0},
     {"3..............3", ".1............1.", "................",
      "................", "................", "................",
      "................", "................"}},
    {"tile mode leaves a different tile alone",
     TOOL_PENCIL,
     1,
     0,
     0,
     1,
     "d1,1 u1,1",
     {"3..............2", 0},
     {"3..............2", ".1..............", "................",
      "................", "................", "................",
      "................", "................"}},
    {"a click outside the drawing does nothing",
     TOOL_PENCIL,
     1,
     0,
     0,
     0,
     "d-1,3 m-5,3 u-5,3",
     {0},
     {"................", "................", "................",
      "................", "................", "................",
      "................", "................"}},
    {"a cancelled stroke leaves nothing",
     TOOL_PENCIL,
     1,
     0,
     0,
     0,
     "d1,1 m6,1 c0,0",
     {0},
     {"................", "................", "................",
      "................", "................", "................",
      "................", "................"}},
};

static void test_table(void) {
	for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		const struct tcase *c = &cases[i];
		struct doc *d = setup(c->before);
		struct ed e;
		int ok;

		ed_init(&e, d);
		e.tool = c->tool;
		e.size = c->size;
		e.brush = c->round ? BRUSH_ROUND : BRUSH_SQUARE;
		e.filled = c->filled;
		e.tilemode = c->tilemode;
		e.color[0] = 1;
		e.color[1] = 2;
		play(&e, c->events);
		ok = matches(d, c->after, 1);
		CHECK(ok && !e.down && !d->act, c->desc);
		ed_free(&e);
		doc_free(d);
	}
}

static const char *const empty[H] = {0};

static void test_undo(void) {
	static const char *const one[H] = {"1111............", 0};
	struct doc *d = setup(empty);
	struct ed e;
	int steps = d->hist.n;

	ed_init(&e, d);
	e.tool = TOOL_LINE;
	play(&e, "d0,0 m7,7 m3,5 m3,0 u3,0");
	CHECK(d->hist.n == steps + 1 && matches(d, one, 1),
	      "a line is one step, whatever its previews");
	CHECK(ed_undo(&e) == 1 && matches(d, empty, 1) && doc_tiles(d) == 0,
	      "and is undone in one go");
	CHECK(ed_redo(&e) == 1 && matches(d, one, 1) && doc_tiles(d) == 1,
	      "and redone");
	e.tool = TOOL_PENCIL;
	play(&e, "d9,5 m9,6");
	CHECK(ed_undo(&e) == -2 && ed_tool(&e, TOOL_FILL) == -2,
	      "no undo or tool change in the middle of a stroke");
	play(&e, "u9,6");
	CHECK(ed_undo(&e) == 1 && matches(d, one, 1), "the stroke is undone");
	ed_free(&e);
	doc_free(d);
}

static void test_pick(void) {
	static const char *const rows[H] = {"..3.............", 0};
	struct doc *d = setup(rows);
	struct ed e;

	ed_init(&e, d);
	e.tool = TOOL_PICK;
	play(&e, "dr2,0 ur2,0");
	CHECK(e.color[1] == 3 && e.color[0] == 1, "the picker takes a color");
	play(&e, "d5,5 u5,5");
	CHECK(e.color[0] == 0, "and transparent from an empty pixel");
	play(&e, "d20,5 u20,5");
	CHECK(e.color[0] == 0 && d->hist.n == 1,
	      "not from outside, and leaves no step");
	ed_free(&e);
	doc_free(d);
}

static void test_locked(void) {
	struct doc *d = setup(empty);
	struct ed e;

	ed_init(&e, d);
	doc_layer_flags(d, 0, DOC_LOCKED);
	play(&e, "d1,1 m5,1 u5,1");
	e.tool = TOOL_FILL;
	play(&e, "d1,1 u1,1");
	CHECK(matches(d, empty, 1), "a locked layer is not painted");
	doc_layer_flags(d, 0, DOC_HIDDEN);
	e.tool = TOOL_PENCIL;
	play(&e, "d1,1 u1,1");
	CHECK(matches(d, empty, 1), "nor a hidden one");
	ed_free(&e);
	doc_free(d);
}

static void test_eraser_end(void) {
	static const char *const rows[H] = {"2222............", "2222............",
	                                    0};
	static const char *const erased[H] = {"2222............",
	                                      ".1..............", 0};
	static const char *const picked[H] = {"22.2............",
	                                      "2222............", 0};
	struct doc *d = setup(rows);
	struct ed e;

	ed_init(&e, d);
	e.tool = TOOL_LINE;
	play(&e, "de0,1 me3,1 ue3,1");
	CHECK(e.tool == TOOL_LINE && !e.erasing,
	      "the eraser end leaves the tool as it was");
	play(&e, "d1,1 u1,1");
	CHECK(matches(d, erased, 1),
	      "it erases by hand whatever the tool, and the tool paints again");
	CHECK(ed_undo(&e) == 1 && ed_undo(&e) == 1 && matches(d, rows, 1),
	      "an erasing stroke is one step");
	doc_layer_flags(d, 0, DOC_LOCKED);
	play(&e, "de0,0 ue0,0");
	CHECK(e.tool == TOOL_LINE && !e.erasing && matches(d, rows, 1),
	      "on a locked layer it does nothing and gives the tool back");
	doc_layer_flags(d, 0, 0);
	e.tool = TOOL_PICK;
	play(&e, "dre2,0 ure2,0");
	CHECK(e.tool == TOOL_PICK && matches(d, picked, 1),
	      "with the picker chosen it erases too");
	ed_free(&e);
	doc_free(d);
}

static void test_selection(void) {
	static const char *const rows[H] = {"1234............", "5...............",
	                                    0};
	static const char *const clip[H] = {"1234............", "5111............",
	                                    0};
	static const char *const flip[H] = {"1243............", "5...............",
	                                    0};
	static const char *const rot[H] = {"123.............", "5.4.............",
	                                   0};
	static const char *const cleared[H] = {"12..............",
	                                       "5...............", 0};
	struct doc *d = setup(rows);
	struct ed e;

	ed_init(&e, d);
	e.tool = TOOL_SELECT;
	play(&e, "d1,1 m!3,2 u!3,2");
	CHECK(d->sel.on && d->sel.r.x == 1 && d->sel.r.y == 1 && d->sel.r.w == 3 &&
	          d->sel.r.h == 3,
	      "shift selects a square");
	play(&e, "d9,5 u9,5");
	CHECK(!d->sel.on, "a click outside the selection drops it");
	play(&e, "d1,1 m3,1 u3,1");
	e.tool = TOOL_PENCIL;
	play(&e, "d0,1 m6,1 u6,1");
	CHECK(matches(d, clip, 1), "painting stays inside the selection");
	CHECK(ed_undo(&e) == 1 && matches(d, rows, 1), "undo the clipped stroke");

	CHECK(ed_select_none(&e) == 0 && !d->sel.on, "select none");
	CHECK(ed_flip(&e, 0) == -2, "nothing to flip without a selection");
	e.tool = TOOL_SELECT;
	play(&e, "d2,0 m3,0 u3,0");
	CHECK(ed_flip(&e, 0) == 0 && matches(d, flip, 1) && d->sel.flt,
	      "a flip lifts the selection and mirrors it");
	CHECK(ed_flip(&e, 0) == 0 && matches(d, rows, 1), "flipping back");
	CHECK(ed_rotate(&e, 1) == 0 && matches(d, rot, 1) && d->sel.r.x == 2 &&
	          d->sel.r.y == 0 && d->sel.r.w == 1 && d->sel.r.h == 2,
	      "a clockwise turn stands the selection up");
	CHECK(ed_rotate(&e, 0) == 0 && matches(d, rows, 1) && d->sel.r.w == 2,
	      "a counterclockwise turn lays it down again");
	CHECK(ed_drop(&e) == 0 && !d->sel.flt && d->sel.on,
	      "dropping keeps the selection");
	CHECK(ed_clear(&e) == 0 && matches(d, cleared, 1) && !d->sel.flt,
	      "clearing empties the selection");
	CHECK(ed_undo(&e) == 1 && matches(d, rows, 1), "undo the clear");
	for (int i = 0; i < 6; i++)
		ed_undo(&e);
	CHECK(matches(d, rows, 1) && !d->sel.flt, "undo back to the start");
	CHECK(ed_select_all(&e) == 0 && d->sel.r.w == W && d->sel.r.h == H,
	      "select all");
	ed_free(&e);
	doc_free(d);
}

static void test_wand(void) {
	static const char *const rows[H] = {"11.1..33........", "1.31..3.........",
	                                    "1111............", 0};
	static const char *const painted[H] = {
	    "11.1..33........", "2.32..3.........", "1111............", 0};
	static const char *const moved[H] = {"......33........", "..3...3.........",
	                                     "................", "................",
	                                     "....11.1........", "....1..1........",
	                                     "....1111........", 0};
	static const char *const flipped[H] = {
	    "......33........", "..3...3.........",
	    "................", "................",
	    "....1.11........", "....1..1........",
	    "....1111........", 0};
	static const char *const cleared[H] = {"......33........",
	                                       "..3...3.........", 0};
	static const char *const turned[H] = {
	    "111...33........", "1.1...3.........", "1...............",
	    "111.............", 0};
	static const char mask[] = "110110011111";
	static const char turn[] = "111101100111";
	struct doc *d = setup(rows);
	struct ed e;
	int ok = 1;

	ed_init(&e, d);
	e.color[1] = 2;
	e.tool = TOOL_WAND;
	play(&e, "d0,0 u0,0");
	ok = d->sel.on && d->sel.r.x == 0 && d->sel.r.y == 0 && d->sel.r.w == 4 &&
	     d->sel.r.h == 3 && d->sel.mask;
	for (int i = 0; ok && i < 12; i++)
		ok &= d->sel.mask->m[i] == mask[i] - '0';
	CHECK(ok, "the wand selects the touching pixels of one color");
	CHECK(d->hist.n == 2 && !e.down, "in one step");
	e.tool = TOOL_PENCIL;
	play(&e, "dr0,1 mr6,1 ur6,1");
	CHECK(matches(d, painted, 1), "painting stays inside its shape");
	ed_undo(&e);
	e.tool = TOOL_SELECT;
	play(&e, "d2,1 u2,1");
	CHECK(!d->sel.on, "a click on a hole of the shape is outside it");
	e.tool = TOOL_WAND;
	play(&e, "d0,0 u0,0");
	e.tool = TOOL_SELECT;
	play(&e, "d3,2 m7,6 u7,6");
	CHECK(matches(d, moved, 1) && d->sel.r.x == 4 && d->sel.r.y == 4,
	      "moving it carries only the shape");
	CHECK(ed_flip(&e, 0) == 0 && matches(d, flipped, 1),
	      "a flip mirrors the shape");
	CHECK(ed_clear(&e) == 0 && matches(d, cleared, 1),
	      "clearing it empties only the shape");
	CHECK(ed_undo(&e) == 1 && matches(d, flipped, 1), "undo the clear");
	e.tool = TOOL_WAND;
	play(&e, "d!6,0 u!6,0");
	CHECK(d->sel.r.x == 4 && d->sel.r.y == 0 && d->sel.r.w == 4 &&
	          d->sel.r.h == 7 && !d->sel.flt && doc_sel_has(&d->sel, 6, 0) &&
	          doc_sel_has(&d->sel, 4, 4) && !doc_sel_has(&d->sel, 5, 4) &&
	          !doc_sel_has(&d->sel, 4, 1),
	      "shift adds to the selection");
	play(&e, "d10,5 u10,5");
	CHECK(doc_sel_has(&d->sel, 10, 5) && doc_sel_has(&d->sel, 5, 4) &&
	          !doc_sel_has(&d->sel, 6, 0),
	      "on an empty pixel it takes the empty area");
	play(&e, "d20,5 u20,5");
	CHECK(!d->sel.on, "outside the drawing it drops the selection");
	for (int i = 0; i < 5; i++)
		ed_undo(&e);
	CHECK(matches(d, rows, 1) && d->sel.mask, "undo back to the start");
	play(&e, "d0,0 u0,0");
	ok = ed_rotate(&e, 1) == 0 && matches(d, turned, 1) && d->sel.r.x == 0 &&
	     d->sel.r.y == 0 && d->sel.r.w == 3 && d->sel.r.h == 4 && d->sel.mask;
	for (int i = 0; ok && i < 12; i++)
		ok &= d->sel.mask->m[i] == turn[i] - '0';
	CHECK(ok, "a turn turns the shape and its pixels");
	ed_free(&e);
	doc_free(d);
}

static void test_tilemode_frames(void) {
	struct doc *d;
	struct ed e;

	if (doc_alloc(&d, W, H, 2, 2) < 0)
		abort();
	d->npal = 4;
	memcpy(d->pal, pal4, sizeof(pal4));
	strcpy(d->layers[0].name, "Top");
	strcpy(d->layers[1].name, "Back");
	doc_begin(d);
	doc_put(d, 0, 1, 0, 0, 3);
	doc_put(d, 1, 1, 15, 7, 3);
	doc_end(d);
	doc_flush(d);
	CHECK(doc_tiles(d) == 1, "a tile and its turned copy in another frame");
	ed_init(&e, d);
	e.tilemode = 1;
	play(&e, "d2,0 u2,0");
	CHECK(doc_get(d, 0, 0, 2, 0) == 1 && doc_get(d, 1, 0, 13, 7) == 1 &&
	          doc_tiles(d) == 1,
	      "tile mode paints the copy in the other frame, on the same layer");
	CHECK(ed_undo(&e) == 1 && doc_get(d, 1, 0, 13, 7) == 0, "and undoes both");
	ed_free(&e);
	doc_free(d);
}

static void test_ellipses(void) {
	int ok = 1;

	for (int a = 0; a < 12 && ok; a++)
		for (int b = 0; b < 12 && ok; b++)
			for (int fill = 0; fill < 2 && ok; fill++) {
				struct doc *d;
				struct ed e;
				int top = 0, bottom = 0, left = 0, right = 0;

				if (doc_new(&d, 16, 16, pal4, 4, "x") < 0)
					abort();
				ed_init(&e, d);
				e.tool = TOOL_ELLIPSE;
				e.filled = fill;
				{
					struct ev dn = {.kind = EV_DOWN, .x = 2, .y = 2};
					struct ev up = {.kind = EV_UP, .x = 2 + a, .y = 2 + b};

					ed_event(&e, &dn);
					ed_event(&e, &up);
				}
				for (int y = 0; y < 16; y++)
					for (int x = 0; x < 16; x++) {
						int v = doc_get(d, 0, 0, x, y);

						if (!v)
							continue;
						ok &= x >= 2 && x <= 2 + a && y >= 2 && y <= 2 + b;
						ok &= doc_get(d, 0, 0, 4 + a - x, y) == v;
						ok &= doc_get(d, 0, 0, x, 4 + b - y) == v;
						top |= y == 2;
						bottom |= y == 2 + b;
						left |= x == 2;
						right |= x == 2 + a;
					}
				ok &= top && bottom && left && right;
				if (!ok)
					printf("# ellipse %dx%d%s\n", a + 1, b + 1,
					       fill ? " filled" : "");
				ed_free(&e);
				doc_free(d);
			}
	CHECK(ok, "ellipses up to 12x12 fill their box and are symmetric");
}

struct state {
	void *buf;
	size_t len;
	struct doc_sel sel;
	int frame, layer;
};

static int grab(struct doc *d, const struct ed *e, struct state *s) {
	char err[DOC_ERR];

	s->sel = d->sel;
	s->frame = e->frame;
	s->layer = e->layer;
	return project_save(d, &s->buf, &s->len, err);
}

static int same(const struct state *a, const struct state *b) {
	return a->len == b->len && !memcmp(a->buf, b->buf, a->len) &&
	       a->sel.on == b->sel.on && a->sel.mask == b->sel.mask &&
	       a->sel.flt == b->sel.flt && a->sel.r.x == b->sel.r.x &&
	       a->sel.r.y == b->sel.r.y && a->sel.r.w == b->sel.r.w &&
	       a->sel.r.h == b->sel.r.h;
}

static void test_clipboard(void) {
	static const char *const rows[H] = {"11.1..33........", "1.31..3.........",
	                                    "1111............", 0};
	static const char *const pasted[H] = {"11.1..33........",
	                                      "1.31..3.........",
	                                      "1111............",
	                                      "..........11.1..",
	                                      "..........1..1..",
	                                      "..........1111..",
	                                      0};
	static const char *const cut[H] = {"......33........", "..3...3.........",
	                                   "................", "................",
	                                   "...11.1.........", "...1..1.........",
	                                   "...1111.........", 0};
	static const char *const dots[H] = {"2.......3.......", 0};
	struct doc *d = setup(rows);
	struct ed e;
	int steps;

	ed_init(&e, d);
	CHECK(ed_copy(&e) == -2 && ed_paste(&e, 0, 0) == -2,
	      "nothing to copy or paste without a selection");
	e.tool = TOOL_WAND;
	play(&e, "d0,0 u0,0");
	steps = d->hist.pos;
	CHECK(ed_copy(&e) == 0 && e.clip.w == 4 && e.clip.h == 3 &&
	          d->hist.pos == steps,
	      "copy takes the selected pixels and leaves no step");
	CHECK(ed_paste(&e, 10, 3) == 0 && matches(d, pasted, 1) && d->sel.flt &&
	          d->sel.r.x == 10 && d->hist.pos == steps + 1,
	      "paste floats them where asked, in one step");
	CHECK(ed_flip(&e, 0) == 0 && ed_undo(&e) == 1 && ed_undo(&e) == 1 &&
	          matches(d, rows, 1) && consistent(d),
	      "the pasted pixels flip, and undo takes them away");
	e.tool = TOOL_WAND;
	play(&e, "d0,0 u0,0");
	CHECK(ed_cut(&e) == 0 && ed_paste(&e, 3, 4) == 0 && matches(d, cut, 1) &&
	          consistent(d),
	      "cut leaves a hole, and paste puts the shape elsewhere");
	CHECK(ed_copy(&e) == 0 && e.clip.w == 4 && ed_paste(&e, 3, 4) == 0 &&
	          matches(d, cut, 1),
	      "a floating paste is copied as it floats");
	ed_free(&e);
	doc_free(d);
	d = setup((const char *const[H]){0});
	ed_init(&e, d);
	e.color[0] = 2;
	e.tilemode = 0;
	CHECK(ed_pixel(&e, 0, 0, 2) == 0 && ed_pixel(&e, 8, 0, 3) == 0 &&
	          matches(d, dots, 1) && ed_pixel(&e, 16, 0, 1) == -2,
	      "a single pixel is painted, and not outside");
	doc_layer_flags(d, 0, DOC_LOCKED);
	CHECK(ed_pixel(&e, 1, 0, 2) == -2 && ed_paste(&e, 0, 0) == -2,
	      "not on a locked layer");
	ed_free(&e);
	doc_free(d);
}

static struct doc *random_doc(void) {
	static const struct doc_ramp ramps[2] = {{"Warm", 3, {1, 2, 3}},
	                                         {"Odd", 2, {3, 1}}};
	struct doc *d;

	if (doc_alloc(&d, W, H, 2, 2) < 0 || doc_reserve_anims(d) < 0 ||
	    doc_reserve_ramps(d) < 0)
		abort();
	d->npal = 4;
	memcpy(d->pal, pal4, sizeof(pal4));
	strcpy(d->layers[0].name, "Top");
	strcpy(d->layers[1].name, "Back");
	d->frames[1].duration = 100;
	d->anims[0] = (struct doc_anim){"a", 1, 1, 1};
	d->nanims = 1;
	memcpy(d->ramps, ramps, sizeof(ramps));
	d->nramps = 2;
	return d;
}

static void random_stroke(struct ed *e) {
	struct ev ev = {.kind = EV_DOWN,
	                .x = rand() % (W + 4) - 2,
	                .y = rand() % (H + 4) - 2,
	                .button = rand() % 2,
	                .mods = (unsigned)(rand() % 2),
	                .axes = (unsigned)(rand() % 4),
	                .pressure = rand() % 1001,
	                .tilt_x = rand() % 121 - 60,
	                .tilt_y = rand() % 121 - 60};
	int moves = rand() % 5;

	e->tool = (enum tool)(rand() % (TOOL_SHADE + 1));
	e->size = 1 + rand() % 4;
	e->brush = (enum brush)(rand() % 3);
	e->angle = rand() % 360;
	e->filled = rand() % 2;
	e->tilemode = rand() % 3 == 0;
	e->pixel_perfect = rand() % 2;
	e->sym = (unsigned)(rand() % 4);
	e->sym_x2 = W - 3 + rand() % 7;
	e->sym_y2 = H - 3 + rand() % 7;
	e->pattern = rand() % 2 ? 2 : 4;
	e->density = 1 + rand() % 16;
	e->ramp = rand() % 3;
	e->color[0] = rand() % 4;
	e->color[1] = rand() % 4;
	ed_event(e, &ev);
	for (int i = 0; i < moves; i++) {
		ev.kind = EV_MOVE;
		ev.x += rand() % 5 - 2;
		ev.y += rand() % 5 - 2;
		ev.pressure = rand() % 1001;
		ed_event(e, &ev);
	}
	ev.kind = rand() % 8 ? EV_UP : EV_CANCEL;
	ed_event(e, &ev);
}

static void random_ramp(struct doc *d) {
	struct doc_ramp r = {"R", 1 + rand() % 3, {0}};
	int used = 0;

	for (int i = 0; i < r.n; i++) {
		int v;

		do
			v = 1 + rand() % 3;
		while (used & 1 << v);
		used |= 1 << v;
		r.entries[i] = (uint8_t)v;
	}
	if (rand() % 3 == 0 && d->nramps)
		doc_ramp_del(d, rand() % d->nramps);
	else
		doc_ramp_set(d, rand() % (d->nramps + 1), &r);
}

static void random_anim(struct ed *e) {
	struct doc *d = e->doc;
	int ai = rand() % d->nanims, n = d->anims[ai].n, k = rand() % n, rc = 0;
	char name[16];
	struct doc_color c = {{TTOA_FIXED, 255, 0, 0, 0, 0, 0}, ""};

	if (ed_ready(e) < 0)
		return;
	snprintf(name, sizeof(name), "n%d", rand() % 6);
	c.c.r = (uint8_t)(rand() % 3 * 100);
	switch (rand() % 11) {
	case 0:
		if (d->nframes < 40)
			rc = doc_anim_add(d, rand() % (d->nanims + 1), name);
		break;
	case 1:
		if (d->nframes + n < 40)
			rc = doc_anim_dup(d, ai, name);
		break;
	case 2:
		if (d->nanims > 1)
			rc = doc_anim_del(d, ai);
		break;
	case 3:
		rc = doc_anim_move(d, ai, rand() % d->nanims);
		break;
	case 4:
		rc = doc_anim_set(d, ai, name, rand() % 2);
		break;
	case 5:
		k = 1 + rand() % (d->nframes - 1);
		if (d->nframes < 40)
			rc = doc_frames_copy(d, k, 1 + rand() % (d->nframes - k), ai,
			                     rand() % (n + 1));
		break;
	case 6:
		if (n > 1)
			rc = doc_frames_del(d, ai, k, 1 + rand() % (n - k - (k == 0)));
		break;
	case 7:
		rc = doc_frame_move(d, ai, k, rand() % n);
		break;
	case 8:
		rc = doc_frames_ms(d, d->anims[ai].first + k, 1, 1 + rand() % 300);
		break;
	case 9:
		rc = doc_frame_color(d, d->anims[ai].first + k, 1 + rand() % 3,
		                     rand() % 3 ? &c : NULL);
		break;
	default:
		rc = doc_pal_set(d, 1 + rand() % 3, &c);
		break;
	}
	ed_settle(e, rc);
}

static void test_random(void) {
	struct doc *d = random_doc();
	struct ed e;
	int ok = 1, step, cycles = 0;

	ed_init(&e, d);
	srand(3);
	for (step = 0; step < 3000 && ok; step++) {
		int r = rand() % 29;

		if (r < 12) {
			random_stroke(&e);
		} else if (r < 14) {
			ed_undo(&e);
		} else if (r < 15) {
			ed_redo(&e);
		} else if (r < 16) {
			ed_flip(&e, rand() % 2);
		} else if (r < 17) {
			ed_rotate(&e, rand() % 2);
		} else if (r < 18) {
			ed_clear(&e);
		} else if (r < 19) {
			ed_drop(&e);
		} else if (r < 20) {
			rand() % 2 ? ed_select_all(&e) : ed_select_none(&e);
		} else if (r < 21) {
			ed_layer(&e, rand() % 2);
		} else if (r < 22) {
			ed_frame(&e, rand() % d->nframes);
		} else if (r < 23) {
			int l = rand() % 2;

			doc_layer_flags(d, l,
			                d->layers[l].flags ^
			                    (rand() % 2 ? DOC_HIDDEN : DOC_LOCKED));
		} else if (r < 24) {
			char name[16];

			snprintf(name, sizeof(name), "c%d", cycles++);
			if (d->nframes < 30 && d->nramps)
				ed_cycle(&e, rand() % d->nramps, rand() % 2 ? 1 : -1,
				         1 + rand() % 200, name);
		} else if (r < 26) {
			random_ramp(d);
		} else if (r < 28) {
			if (rand() % 3)
				random_anim(&e);
			else if (rand() % 2)
				rand() % 2 ? ed_copy(&e) : ed_cut(&e);
			else
				ed_paste(&e, rand() % 20 - 2, rand() % 12 - 2);
		} else {
			struct state a, b;
			int n = 0;

			ok &= grab(d, &e, &a) == 0;
			while (n < 8 && ed_undo(&e) == 1)
				n++;
			while (n-- > 0)
				ed_redo(&e);
			ok &= grab(d, &e, &b) == 0 && same(&a, &b);
			free(a.buf);
			free(b.buf);
		}
		ok &= !e.down && !d->act && !e.touched && e.frame < d->nframes &&
		      e.layer < d->nlayers && consistent(d);
	}
	CHECK(ok, "3000 random steps with every tool, cycles, ramps, animations "
	          "and frames keep the merge and the counter right, and undo and "
	          "redo come back to the same drawing");
	if (!ok)
		printf("# failed at step %d\n", step);
	ed_free(&e);
	doc_free(d);
}

int main(void) {
	test_table();
	test_undo();
	test_pick();
	test_locked();
	test_eraser_end();
	test_selection();
	test_wand();
	test_clipboard();
	test_tilemode_frames();
	test_ellipses();
	test_random();
	return test_summary();
}
