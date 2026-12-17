#include <stdlib.h>
#include <string.h>

#include "compose.c"
#include "icon-art.c"
#include "icons.c"
#include "test.h"

#define W 80
#define H 64
#define CW 8
#define CH 16

static struct scene sc;
static struct comp cp;
static uint32_t tone[TONE_ARGB] = {
    [TONE_BACKGROUND] = 0xff101010u, [TONE_SURFACE] = 0xff202020u,
    [TONE_RAISED] = 0xff303030u,     [TONE_TEXT] = 0xffe0e0e0u,
    [TONE_DIM] = 0xff808080u,        [TONE_BORDER] = 0xff404040u,
    [TONE_FOCUS] = 0xff0000ffu,      [TONE_ACCENT] = 0xff00ff00u,
    [TONE_ALERT] = 0xffff0000u,
};
static const int img[COMP_IMAGES][2] = {{0, 0}, {8, 8}, {0, 0}, {0, 0}};
static struct sc_cell cells[(W / CW) * (H / CH)];

static struct sc_shape *add(int kind, struct rect r, int fill) {
	struct sc_shape *s = &sc.s[sc.ns++];

	memset(s, 0, sizeof(*s));
	s->kind = kind;
	s->r = r;
	s->fill.tone = fill;
	sc.l[sc.nl - 1].n++;
	return s;
}

static void layer(void) {
	sc.l[sc.nl].first = sc.ns;
	sc.l[sc.nl].n = 0;
	sc.nl++;
}

static void boxes(void) {
	for (int k = 0; k < sc.nl; k++) {
		struct rect b = {0, 0, 0, 0};

		for (int i = sc.l[k].first; i < sc.l[k].first + sc.l[k].n; i++)
			b = comp_join(b, sc.s[i].r);
		sc.l[k].box = b;
	}
}

static void build(void) {
	struct sc_shape *d;

	memset(&sc, 0, sizeof(sc));
	sc.cols = W / CW;
	sc.rows = H / CH;
	sc.cw = CW;
	sc.ch = CH;
	sc.cell = cells;
	memset(cells, 0, sizeof(cells));
	layer();
	add(SC_RECT, (struct rect){0, 0, 16, 16}, TONE_ACCENT);
	d = add(SC_DRAW, (struct rect){16, 16, 32, 32}, TONE_NONE);
	d->image = 1;
	add(SC_RECT, (struct rect){40, 40, 16, 16}, TONE_ALERT);
	add(SC_RECT, (struct rect){50, 50, 20, 10}, TONE_FOCUS);
	add(SC_RECT, (struct rect){64, 0, 16, 16}, TONE_SURFACE);
	boxes();
}

static uint32_t at(const uint32_t *px, int x, int y) {
	return px[(size_t)y * W + (size_t)x];
}

static void test_order(void) {
	build();
	CHECK(comp_frame(&cp, &sc, W, H, tone, img) == 1, "the first frame paints");
	CHECK(cp.ndraw == 1 && cp.draw[0].image == 1 && cp.draw[0].dest.x == 16 &&
	          cp.draw[0].dest.w == 32,
	      "a drawing fits whole at a whole scale");
	CHECK(at(cp.under, 2, 2) == tone[TONE_ACCENT] && !at(cp.over, 2, 2),
	      "a shape before the drawing goes under it");
	CHECK(at(cp.over, 42, 42) == tone[TONE_ALERT],
	      "a shape after the drawing and on it goes over it");
	CHECK(at(cp.over, 66, 55) == tone[TONE_FOCUS],
	      "a shape on one over the drawing goes over too");
	CHECK(at(cp.under, 70, 2) == tone[TONE_SURFACE] && !at(cp.over, 70, 2),
	      "a shape away from the drawing stays under");
	CHECK(at(cp.under, 30, 30) == tone[TONE_BACKGROUND],
	      "the background fills what is left");
}

static void test_idle(void) {
	build();
	comp_frame(&cp, &sc, W, H, tone, img);
	CHECK(comp_frame(&cp, &sc, W, H, tone, img) == 0 && cp.ndirty == 0,
	      "the same scene paints nothing");
	cells[1 * (W / CW) + 3].cp = 'x';
	CHECK(comp_frame(&cp, &sc, W, H, tone, img) == 1 && cp.ndirty == 1 &&
	          cp.dirty[0].x == 2 * CW && cp.dirty[0].y == CH &&
	          cp.dirty[0].w == 3 * CW && cp.dirty[0].h == CH,
	      "a cell paints its row from the cell before to the cell after");
	sc.s[4].fill.tone = TONE_ALERT;
	CHECK(comp_frame(&cp, &sc, W, H, tone, img) == 1 &&
	          at(cp.under, 70, 2) == tone[TONE_ALERT] &&
	          at(cp.under, 2, 2) == tone[TONE_ACCENT],
	      "a shape that changes paints again");
	tone[TONE_ACCENT] = 0xff00aa00u;
	CHECK(comp_frame(&cp, &sc, W, H, tone, img) == 1 && cp.ndirty == 1 &&
	          cp.dirty[0].w == W && cp.dirty[0].h == H,
	      "another theme paints it all");
	CHECK(comp_frame(&cp, &sc, 64, 48, tone, img) == 1 && cp.w == 64 &&
	          cp.dirty[0].w == 64,
	      "another size paints it all");
}

static void test_fit(void) {
	struct sc_shape s;

	memset(&s, 0, sizeof(s));
	s.r = (struct rect){0, 0, 100, 50};
	struct rect d = comp_fit(&s, 8, 8);
	CHECK(d.w == 48 && d.h == 48 && d.x == 26 && d.y == 1,
	      "fitted at the largest whole scale, centred");
	s.r = (struct rect){0, 0, 4, 2};
	d = comp_fit(&s, 8, 8);
	CHECK(d.w == 2 && d.h == 2, "smaller than a pixel a cell, it shrinks");
	s.scale = 3 * SCENE_UNIT;
	s.ix = -5;
	s.iy = 7;
	d = comp_fit(&s, 8, 4);
	CHECK(d.x == -5 && d.y == 7 && d.w == 24 && d.h == 12,
	      "a scale places it at its corner");
	CHECK(comp_premul(0x80ff0000u) == 0x80800000u, "colors are premultiplied");
}

int main(void) {
	comp_init(&cp);
	test_order();
	test_idle();
	test_fit();
	comp_free(&cp);
	return test_summary();
}
