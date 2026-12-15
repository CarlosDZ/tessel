#include <stdlib.h>
#include <string.h>

#include "doc.c"
#include "paint.c"
#include "select.c"
#include "test.h"
#include "tile.c"
#include "tool.c"
#include "undo.c"

#define W 16
#define H 8

static struct doc_color pal4[4] = {
    {{TTOA_FIXED, 0, 0, 0, 0, 0, 0}, ""},
    {{TTOA_FIXED, 255, 255, 0, 0, 0, 0}, ""},
    {{TTOA_FIXED, 255, 0, 255, 0, 0, 0}, ""},
    {{TTOA_FIXED, 255, 0, 0, 255, 0, 0}, ""},
};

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

static struct doc *setup(const char *const *rows) {
	struct doc *d;

	if (doc_new(&d, W, H, pal4, 4, "Line") < 0)
		abort();
	doc_begin(d);
	for (int y = 0; y < H && rows[y]; y++)
		for (int x = 0; x < W; x++)
			if (rows[y][x] != '.')
				doc_put(d, 0, 0, x, y, rows[y][x] - '0');
	doc_end(d);
	doc_flush(d);
	return d;
}

static void play(struct ed *e, const char *events) {
	const char *p = events;

	while (*p) {
		struct ev ev = {0};
		char kind = *p++;

		ev.kind = kind == 'd'   ? EV_DOWN
		          : kind == 'm' ? EV_MOVE
		          : kind == 'u' ? EV_UP
		                        : EV_CANCEL;
		if (*p == 'r') {
			ev.button = 1;
			p++;
		}
		if (*p == '!') {
			ev.mods = MOD_SHIFT;
			p++;
		}
		ev.x = (int)strtol(p, (char **)&p, 10);
		p++;
		ev.y = (int)strtol(p, (char **)&p, 10);
		while (*p == ' ')
			p++;
		ed_event(e, &ev);
	}
}

static int matches(const struct doc *d, const char *const *rows, int print) {
	int ok = 1;

	for (int y = 0; y < H; y++)
		for (int x = 0; x < W; x++) {
			int want = rows[y] && rows[y][x] != '.' ? rows[y][x] - '0' : 0;

			ok &= doc_get(d, 0, 0, x, y) == want;
		}
	if (!ok && print)
		for (int y = 0; y < H; y++) {
			printf("#   ");
			for (int x = 0; x < W; x++) {
				int v = doc_get(d, 0, 0, x, y);

				putchar(v ? '0' + v : '.');
			}
			printf("   %s\n", rows[y] ? rows[y] : "");
		}
	return ok;
}

static void test_table(void) {
	for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		const struct tcase *c = &cases[i];
		struct doc *d = setup(c->before);
		struct ed e;
		int ok;

		ed_init(&e, d);
		e.tool = c->tool;
		e.size = c->size;
		e.round = c->round;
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
					struct ev dn = {EV_DOWN, 2, 2, 0, 0};
					struct ev up = {EV_UP, 2 + a, 2 + b, 0, 0};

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

static int brute_ok(const struct doc *d) {
	static uint8_t seen[4 * 64][64];
	int n = 0;

	for (int f = 0; f < d->nframes; f++)
		for (int cell = 0; cell < d->ncells; cell++) {
			uint8_t t[64] = {0}, v[4][64];
			int best = 0, any = 0, dup = 0;

			for (int p = 0; p < 64; p++) {
				int x = cell % d->cols * 8 + p % 8,
				    y = cell / d->cols * 8 + p / 8;

				for (int l = 0; l < d->nlayers && !t[p]; l++)
					if (!(d->layers[l].flags & DOC_HIDDEN))
						t[p] = (uint8_t)doc_get(d, f, l, x, y);
				if (x < d->w && y < d->h && doc_pixel(d, f, x, y) != t[p])
					return 0;
				any |= t[p];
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
	return n == doc_tiles(d);
}

struct state {
	uint8_t px[2][2][H][W];
	struct doc_sel sel;
};

static void grab(const struct doc *d, struct state *s) {
	memset(s, 0, sizeof(*s));
	for (int f = 0; f < 2; f++)
		for (int l = 0; l < 2; l++)
			for (int y = 0; y < H; y++)
				for (int x = 0; x < W; x++)
					s->px[f][l][y][x] = (uint8_t)doc_get(d, f, l, x, y);
	s->sel = d->sel;
}

static void test_random(void) {
	struct doc *d;
	struct ed e;
	int ok = 1, step;

	if (doc_alloc(&d, W, H, 2, 2) < 0)
		abort();
	d->npal = 4;
	memcpy(d->pal, pal4, sizeof(pal4));
	strcpy(d->layers[0].name, "Top");
	strcpy(d->layers[1].name, "Back");
	ed_init(&e, d);
	srand(3);
	for (step = 0; step < 3000 && ok; step++) {
		int r = rand() % 24;

		if (r < 12) {
			struct ev ev = {EV_DOWN, rand() % (W + 4) - 2, rand() % (H + 4) - 2,
			                rand() % 2, (unsigned)(rand() % 2)};
			int moves = rand() % 4;

			e.tool = (enum tool)(rand() % 9);
			e.size = 1 + rand() % 4;
			e.round = rand() % 2;
			e.filled = rand() % 2;
			e.tilemode = rand() % 3 == 0;
			e.color[0] = rand() % 4;
			e.color[1] = rand() % 4;
			ed_event(&e, &ev);
			for (int i = 0; i < moves; i++) {
				ev.kind = EV_MOVE;
				ev.x += rand() % 9 - 4;
				ev.y += rand() % 7 - 3;
				ed_event(&e, &ev);
			}
			ev.kind = rand() % 8 ? EV_UP : EV_CANCEL;
			ed_event(&e, &ev);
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
			ed_frame(&e, rand() % 2);
		} else if (r < 23) {
			int l = rand() % 2;

			doc_layer_flags(d, l,
			                d->layers[l].flags ^
			                    (rand() % 2 ? DOC_HIDDEN : DOC_LOCKED));
		} else {
			struct state a, b;
			int n = 0;

			grab(d, &a);
			while (n < 8 && ed_undo(&e) == 1)
				n++;
			while (n-- > 0)
				ed_redo(&e);
			grab(d, &b);
			ok &= !memcmp(&a, &b, sizeof(a));
		}
		ok &= !e.down && !d->act && brute_ok(d);
	}
	CHECK(ok, "3000 random tool steps keep the merge and the counter right, "
	          "and undo and redo come back to the same state");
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
	test_selection();
	test_tilemode_frames();
	test_ellipses();
	test_random();
	return test_summary();
}
