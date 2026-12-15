#include <stdlib.h>
#include <string.h>

#include "anim.c"
#include "doc.c"
#include "paint.c"
#include "select.c"
#include "test.h"
#include "tile.c"
#include "tool.c"
#include "undo.c"

#include "canvas.h"

struct bcase {
	const char *desc;
	const char *opts;
	const char *events;
	const char *before[H];
	const char *after[H];
};

static const struct bcase cases[] = {
    {"pixel perfect takes out the corners of a staircase",
     "pencil pp",
     "d0,0 m1,0 m1,1 m2,1 m2,2 u2,2",
     {0},
     {"1...............", ".1..............", "..1.............", 0}},
    {"without it the corners stay",
     "pencil",
     "d0,0 m1,0 m1,1 m2,1 m2,2 u2,2",
     {0},
     {"11..............", ".11.............", "..1.............", 0}},
    {"a corner gives back what was under it",
     "pencil pp",
     "d0,0 m1,0 m1,1 u1,1",
     {"3333............", 0},
     {"1333............", ".1..............", 0}},
    {"symmetry left and right",
     "pencil symx",
     "d2,1 u2,1",
     {0},
     {"................", "..1..........1..", 0}},
    {"symmetry in four",
     "pencil symx symy",
     "d2,1 u2,1",
     {0},
     {"................", "..1..........1..", "................",
      "................", "................", "................",
      "..1..........1..", 0}},
    {"an axis through a pixel paints it once",
     "pencil symx x9",
     "d2,0 m4,0 u4,0",
     {0},
     {"..11111.........", 0}},
    {"a mirrored line",
     "line symx",
     "d1,1 u4,3",
     {0},
     {"................", ".1............1.", "..11........11..",
      "....1......1....", 0}},
    {"a mirrored filled rectangle",
     "rect filled symy",
     "d1,0 u2,1",
     {0},
     {".11.............", ".11.............", "................",
      "................", "................", "................",
      ".11.............", ".11............."}},
    {"the mirror of a brush of 2 is exact",
     "pencil s2 symx",
     "d1,1 u1,1",
     {0},
     {"................", ".11..........11.", ".11..........11.", 0}},
    {"a flat brush at 0 degrees is a bar",
     "pencil s4 flat a0",
     "d5,3 u5,3",
     {0},
     {"................", "................", "................",
      "....1111........", 0}},
    {"at 90 degrees it stands",
     "pencil s4 flat a90",
     "d5,3 u5,3",
     {0},
     {"................", ".....1..........", ".....1..........",
      ".....1..........", ".....1..........", 0}},
    {"at 45 degrees it leans",
     "pencil s3 flat a45",
     "d5,3 u5,3",
     {0},
     {"................", "................", "......1.........",
      ".....1..........", "....1...........", 0}},
    {"the tilt of the pen turns it",
     "pencil s3 flat a0",
     "d5,3/0,30 u5,3/0,30",
     {0},
     {"................", "................", ".....1..........",
      ".....1..........", ".....1..........", 0}},
    {"a pen nearly upright keeps the angle",
     "pencil s3 flat a0",
     "d5,3/3,4 u5,3/3,4",
     {0},
     {"................", "................", "................",
      "....111.........", 0}},
    {"the tilt can be turned off",
     "pencil s3 flat a0 notilt",
     "d5,3/0,30 u5,3/0,30",
     {0},
     {"................", "................", "................",
      "....111.........", 0}},
    {"full pressure gives the whole brush",
     "pencil s5",
     "d5,3@1000 u5,3@1000",
     {0},
     {"................", "...11111........", "...11111........",
      "...11111........", "...11111........", "...11111........", 0}},
    {"half pressure, half the brush",
     "pencil s5",
     "d5,3@500 u5,3@500",
     {0},
     {"................", "................", "....111.........",
      "....111.........", "....111.........", 0}},
    {"a light touch is one pixel",
     "pencil s5",
     "d5,3@0 u5,3@0",
     {0},
     {"................", "................", "................",
      ".....1..........", 0}},
    {"the stroke follows the pressure",
     "pencil s3",
     "d1,3@0 m6,3@1000 u6,3@1000",
     {0},
     {"................", "................", ".1111111........",
      ".1111111........", ".1111111........", 0}},
    {"the pressure can be turned off",
     "pencil s3 nosize",
     "d5,3@0 u5,3@0",
     {0},
     {"................", "................", "....111.........",
      "....111.........", "....111.........", 0}},
    {"the eraser follows the pressure",
     "eraser s3",
     "d5,3@0 u5,3@0",
     {"3333333333333333", "3333333333333333", "3333333333333333",
      "3333333333333333", "3333333333333333", 0},
     {"3333333333333333", "3333333333333333", "3333333333333333",
      "33333.3333333333", "3333333333333333", 0}},
    {"a 2x2 pattern at half",
     "dither s4 p2 d8",
     "d2,2 u2,2",
     {0},
     {"................", ".1212...........", ".2121...........",
      ".1212...........", ".2121...........", 0}},
    {"a 2x2 pattern at a quarter",
     "dither s4 p2 d4",
     "d2,2 u2,2",
     {0},
     {"................", ".2222...........", ".2121...........",
      ".2222...........", ".2121...........", 0}},
    {"a 4x4 pattern at a quarter",
     "dither s4 p4 d4",
     "d5,5 u5,5",
     {0},
     {"................", "................", "................",
      "................", "....1212........", "....2222........",
      "....1212........", "....2222........"}},
    {"a light touch thins the pattern",
     "dither s4 p2 d16 nosize",
     "d2,2@0 u2,2@0",
     {0},
     {"................", ".2222...........", ".2121...........",
      ".2222...........", ".2121...........", 0}},
    {"full pressure fills it",
     "dither s4 p2 d4 nosize",
     "d2,2@1000 u2,2@1000",
     {0},
     {"................", ".1111...........", ".1111...........",
      ".1111...........", ".1111...........", 0}},
    {"the density ignores the pressure when turned off",
     "dither s4 p2 d4 nosize nodots",
     "d2,2@1000 u2,2@1000",
     {0},
     {"................", ".2222...........", ".2121...........",
      ".2222...........", ".2121...........", 0}},
    {"the right button swaps the two colors",
     "dither s4 p2 d8",
     "dr2,2 ur2,2",
     {0},
     {"................", ".2121...........", ".1212...........",
      ".2121...........", ".1212...........", 0}},
    {"shading takes a tone down",
     "shade",
     "d1,0 m3,0 u3,0",
     {"1233............", 0},
     {"1122............", 0}},
    {"the right button takes it up",
     "shade",
     "dr0,0 mr3,0 ur3,0",
     {"1233............", 0},
     {"2333............", 0}},
    {"a stroke shades each pixel once",
     "shade s3",
     "d1,1 m2,1 m1,1 u1,1",
     {"3333............", "3333............", "3333............",
      "3333............", 0},
     {"2222............", "2222............", "2222............",
      "3333............", 0}},
    {"colors outside the ramp stay",
     "shade r1",
     "d0,0 m3,0 u3,0",
     {"1233............", 0},
     {"3233............", 0}},
    {"shading with symmetry",
     "shade symx",
     "d0,0 u0,0",
     {"2..............2", 0},
     {"1..............1", 0}},
    {"a pixel-perfect shade gives the corner back",
     "shade pp",
     "d0,0 m1,0 m1,1 u1,1",
     {"333.............", "333.............", 0},
     {"233.............", "323.............", 0}},
    {"shading without a ramp does nothing",
     "shade r7",
     "d0,0 m3,0 u3,0",
     {"1233............", 0},
     {"1233............", 0}},
};

static void configure(struct ed *e, const char *opts) {
	static const struct {
		const char *word;
		enum tool tool;
	} tools[] = {{"pencil", TOOL_PENCIL}, {"eraser", TOOL_ERASER},
	             {"line", TOOL_LINE},     {"rect", TOOL_RECT},
	             {"dither", TOOL_DITHER}, {"shade", TOOL_SHADE}};
	char buf[128], *w, *save;

	snprintf(buf, sizeof(buf), "%s", opts);
	for (w = strtok_r(buf, " ", &save); w; w = strtok_r(NULL, " ", &save)) {
		int v = atoi(w + 1), hit = 0;

		for (size_t i = 0; i < sizeof(tools) / sizeof(tools[0]); i++)
			if (!strcmp(w, tools[i].word)) {
				e->tool = tools[i].tool;
				hit = 1;
			}
		if (hit)
			continue;
		if (!strcmp(w, "pp"))
			e->pixel_perfect = 1;
		else if (!strcmp(w, "symx"))
			e->sym |= SYM_X;
		else if (!strcmp(w, "symy"))
			e->sym |= SYM_Y;
		else if (!strcmp(w, "flat"))
			e->brush = BRUSH_FLAT;
		else if (!strcmp(w, "filled"))
			e->filled = 1;
		else if (!strcmp(w, "nosize"))
			e->pen_size = 0;
		else if (!strcmp(w, "nodots"))
			e->pen_density = 0;
		else if (!strcmp(w, "notilt"))
			e->pen_tilt = 0;
		else if (w[0] == 's')
			e->size = v;
		else if (w[0] == 'a')
			e->angle = v;
		else if (w[0] == 'p')
			e->pattern = v;
		else if (w[0] == 'd')
			e->density = v;
		else if (w[0] == 'r')
			e->ramp = v;
		else if (w[0] == 'x')
			e->sym_x2 = v;
		else if (w[0] == 'y')
			e->sym_y2 = v;
	}
}

static void test_table(void) {
	for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		const struct bcase *c = &cases[i];
		struct doc *d = setup(c->before);
		struct ed e;

		ed_init(&e, d);
		e.color[0] = 1;
		e.color[1] = 2;
		configure(&e, c->opts);
		play(&e, c->events);
		CHECK(matches(d, c->after, 1) && !e.down && !d->act && !e.touched &&
		          consistent(d),
		      c->desc);
		ed_free(&e);
		doc_free(d);
	}
}

static void test_pp_undo(void) {
	static const char *const empty[H] = {0};
	static const char *const stairs[H] = {
	    "1...............", ".1..............", "..1.............", 0};
	struct doc *d = setup(empty);
	struct ed e;

	ed_init(&e, d);
	e.pixel_perfect = 1;
	play(&e, "d0,0 m1,0 m1,1 m2,1 m2,2 u2,2");
	CHECK(matches(d, stairs, 1) && doc_tiles(d) == 1,
	      "a pixel-perfect stroke keeps the tile count right");
	CHECK(ed_undo(&e) == 1 && matches(d, empty, 1) && doc_tiles(d) == 0,
	      "and is undone in one step");
	ed_free(&e);
	doc_free(d);
}

static void test_tilemode_shade(void) {
	static const char *const before[H] = {"3......33......3", 0};
	static const char *const after[H] = {"2......22......2", 0};
	struct doc *d = setup(before);
	struct ed e;

	ed_init(&e, d);
	e.tool = TOOL_SHADE;
	e.tilemode = 1;
	play(&e, "d0,0 m7,0 m8,0 m15,0 u15,0");
	CHECK(matches(d, after, 1),
	      "in tile mode a copy is shaded once, however often it is crossed");
	ed_free(&e);
	doc_free(d);
}

int main(void) {
	test_table();
	test_pp_undo();
	test_tilemode_shade();
	return test_summary();
}
