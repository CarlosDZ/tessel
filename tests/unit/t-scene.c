#include <limits.h>
#include <stdlib.h>
#include <string.h>

#include "anim.c"
#include "app.c"
#include "ase.c"
#include "decode.c"
#include "doc.c"
#include "export.c"
#include "gif.c"
#include "icon-art.c"
#include "icons.c"
#include "import.c"
#include "keys.c"
#include "layout.c"
#include "paint.c"
#include "png.c"
#include "project.c"
#include "refs.c"
#include "scene.c"
#include "select.c"
#include "settings.c"
#include "templates.c"
#include "test.h"
#include "text-langs.c"
#include "text.c"
#include "theme.c"
#include "tile.c"
#include "tool.c"
#include "ui.c"
#include "undo.c"

#define COLS 200
#define ROWS 56
#define CW 9
#define CH 18

static struct app a;
static struct scene sc;
static struct theme *th;

static const char theme_text[] = "color1 = aa0000\n"
                                 "color4 = 0000aa\n"
                                 "accent = 3388ff\n"
                                 "surface = 202020\n"
                                 "background = 0f1417\n";

static void fresh(int w, int h) {
	app_free(&a);
	app_init(&a, NULL, 0);
	app_theme(&a, th);
	app_resize(&a, COLS, ROWS, CW, CH);
	app_new_doc(&a, w, h);
}

static int row_has(int y, const char *s) {
	char line[COLS * 4 + 1];
	size_t n = 0;

	for (int x = 0; x < sc.cols; x++) {
		uint32_t cp = sc.cell[y * sc.cols + x].cp;

		if (cp < 0x80)
			line[n++] = (char)cp;
		else
			line[n++] = '#';
	}
	line[n] = 0;
	return strstr(line, s) != NULL;
}

static const struct sc_shape *drawn(int image) {
	for (int i = 0; i < sc.ns; i++)
		if (sc.s[i].kind == SC_DRAW && sc.s[i].image == image)
			return &sc.s[i];
	return NULL;
}

static int is_checker(const struct sc_shape *c, uint32_t argb) {
	(void)argb;
	return c->kind == SC_DRAW && c->image == SCENE_CHECKER &&
	       c->scale == SCENE_CHECKER_PX * SCENE_UNIT && c->ix == c->r.x &&
	       c->iy == c->r.y;
}

static int is_fill(const struct sc_shape *c, uint32_t argb) {
	return c->kind == SC_RECT && c->fill.tone == TONE_ARGB &&
	       c->fill.argb == argb;
}

static int drawn_on(int (*is)(const struct sc_shape *, uint32_t),
                    uint32_t argb) {
	int n = 0;

	for (int i = 0; i + 1 < sc.ns; i++) {
		const struct sc_shape *c = &sc.s[i], *d = &sc.s[i + 1];
		struct rect box = d->r;

		if (!is(c, argb) || d->kind != SC_DRAW || d->image != SCENE_CANVAS)
			continue;
		if (d->scale) {
			struct rect img = {d->ix, d->iy, a.doc->w * d->scale / SCENE_UNIT,
			                   a.doc->h * d->scale / SCENE_UNIT};

			box = sc_clip(img, d->r);
		}
		n += c->r.x == box.x && c->r.y == box.y && c->r.w == box.w &&
		     c->r.h == box.h;
	}
	return n;
}

static int layer_of(const struct sc_shape *s) {
	int i = (int)(s - sc.s);

	for (int l = 0; l < sc.nl; l++)
		if (i >= sc.l[l].first && i < sc.l[l].first + sc.l[l].n)
			return l;
	return -1;
}

static int count_color(int tone, int w, int h) {
	int n = 0;

	for (int i = 0; i < sc.ns; i++)
		n += sc.s[i].kind == SC_RECT && sc.s[i].fill.tone == tone &&
		     sc.s[i].r.w == w && sc.s[i].r.h == h;
	return n;
}

static void test_basic(void) {
	const struct sc_shape *s;

	fresh(32, 32);
	CHECK(scene_build(&sc, &a) == 0 && sc.cols == COLS && sc.rows == ROWS,
	      "a scene has the size of the screen");
	CHECK(row_has(0, "File") && row_has(0, "Edit"),
	      "the menu bar writes its names in the cells");
	s = drawn(SCENE_CANVAS);
	CHECK(s && s->scale == a.zoom * SCENE_UNIT &&
	          s->ix == a.place.canvas.x * CW + a.ox &&
	          s->iy == a.place.canvas.y * CH + a.oy &&
	          s->r.w == a.place.canvas.w * CW,
	      "the canvas draws the drawing at its zoom and place");
	CHECK(sc.canvas_frame == 0 && sc.preview_frame == -1,
	      "the canvas shows the frame being edited");
	CHECK(drawn_on(is_checker, 0) == 1,
	      "the canvas sits on a checker, so a color like the panel shows");
	CHECK(sc.checker_w == (COLS * CW + 7) / 8 &&
	          sc.checker_h == (ROWS * CH + 7) / 8 &&
	          sc.checker[0] != sc.checker[1],
	      "the checker covers the screen in squares of two colors");
	CHECK(sc.dropped == 0 && sc.ns <= SCENE_SHAPES && sc.nl <= SCENE_LAYERS,
	      "the screen fits in its shapes and layers");
	for (int y = a.place.canvas.y; y < a.place.canvas.y + a.place.canvas.h; y++)
		for (int x = a.place.canvas.x; x < a.place.canvas.x + a.place.canvas.w;
		     x++)
			if (sc.cell[y * COLS + x].cp != ' ') {
				CHECK(0, "no letter over the canvas");
				return;
			}
	CHECK(1, "no letter over the canvas");
}

static void test_full(void) {
	struct doc_color c = {{TTOA_FIXED, 255, 1, 2, 3, 0, 0}, ""};
	int layers;

	fresh(64, 64);
	while (a.doc->npal < TTOAP_PALETTE_MAX)
		doc_pal_add(a.doc, &c);
	a.set.grid = 1;
	a.ed.tilemode = 1;
	app_act(&a, ACT_SYM_X, 1);
	app_act(&a, ACT_SELECT_ALL, 1);
	app_dialog(&a, DLG_SETTINGS, 0);
	scene_build(&sc, &a);
	layers = sc.nl;
	CHECK(sc.dropped == 0 && sc.ns <= SCENE_SHAPES,
	      "the whole interface fits, with 256 colors, the grid and a dialog");
	CHECK(layers <= SCENE_LAYERS, "the whole interface fits in its layers");
	CHECK(count_color(TONE_ARGB, CW * 2 - 2, CH - 2) >= 100,
	      "each color of the palette is a swatch");
}

static int grid_lines(void) {
	const struct sc_shape *s = drawn(SCENE_CANVAS);
	int n = 0;

	for (int i = 0; s && i < sc.ns; i++)
		n += layer_of(&sc.s[i]) == layer_of(s) && sc.s[i].kind == SC_RECT &&
		     sc.s[i].fill.tone == TONE_GRID &&
		     (sc.s[i].r.w == 1 || sc.s[i].r.h == 1);
	return n;
}

static void test_overlays(void) {
	const struct sc_shape *s;

	fresh(16, 16);
	scene_build(&sc, &a);
	CHECK(a.set.grid && a.zoom >= 8 && grid_lines() == 30,
	      "the pixel grid draws a line between pixels");
	a.zoom = 4;
	a.fit = 0;
	scene_build(&sc, &a);
	CHECK(grid_lines() == 0, "the grid waits for a zoom of 8");
	a.zoom = 8;
	CHECK(app_act(&a, ACT_GRID, 1) == 0 && !a.set.grid && a.req == REQ_SETTINGS,
	      "it can be turned off, and that is kept");
	scene_build(&sc, &a);
	CHECK(grid_lines() == 0, "then it is not drawn");
	fresh(16, 16);
	app_act(&a, ACT_SELECT_ALL, 1);
	scene_build(&sc, &a);
	s = drawn(SCENE_CANVAS);
	CHECK(count_color(TONE_ACCENT, 16 * a.zoom, 1) == 2 &&
	          count_color(TONE_ACCENT, 1, 16 * a.zoom) == 2,
	      "a selection is outlined");
	a.ox = -1000;
	a.fit = 0;
	scene_build(&sc, &a);
	s = drawn(SCENE_CANVAS);
	for (int i = 0; i < sc.ns; i++)
		if (layer_of(&sc.s[i]) == layer_of(s) && sc.s[i].kind == SC_RECT &&
		    (sc.s[i].r.x < s->r.x || sc.s[i].r.y < s->r.y ||
		     sc.s[i].r.x + sc.s[i].r.w > s->r.x + s->r.w ||
		     sc.s[i].r.y + sc.s[i].r.h > s->r.y + s->r.h)) {
			CHECK(0, "what goes over the canvas stays inside it");
			return;
		}
	CHECK(1, "what goes over the canvas stays inside it");
}

static void test_preview(void) {
	const struct sc_shape *s;

	fresh(16, 16);
	doc_anim_add(a.doc, 0, "walk");
	a.ed.frame = a.doc->anims[0].first;
	scene_build(&sc, &a);
	s = drawn(SCENE_PREVIEW);
	CHECK(!s && sc.preview_frame == -1,
	      "a still preview shows the canvas picture");
	app_act(&a, ACT_PLAY, 1);
	scene_build(&sc, &a);
	s = drawn(SCENE_PREVIEW);
	CHECK(s && s->scale == 0 && sc.preview_frame == a.ed.frame,
	      "a playing preview has its own picture, fitted");
}

static void test_under(void) {
	struct doc_color c = {{TTOA_FIXED, 255, 0x12, 0x34, 0x56, 0, 0}, ""};

	fresh(16, 16);
	scene_build(&sc, &a);
	CHECK(sc.stage == 0xff0f1417u && drawn_on(is_checker, 0) == 1 &&
	          drawn_on(is_fill, sc.stage) == 1,
	      "a checker under the drawing, the preview on the Tundra background");
	CHECK(app_act(&a, ACT_UNDER_TUNDRA, 1) == 0 &&
	          a.set.under == UNDER_TUNDRA && a.req == REQ_SETTINGS &&
	          app_on(&a, ACT_UNDER_TUNDRA) && !app_on(&a, ACT_UNDER_CHECKER),
	      "the Tundra background can go under the drawing instead");
	scene_build(&sc, &a);
	CHECK(!drawn(SCENE_CHECKER) && drawn_on(is_fill, sc.stage) == 2,
	      "and then it is drawn there");
	a.ed.color[0] = doc_pal_add(a.doc, &c);
	CHECK(app_act(&a, ACT_UNDER_COLOR, 1) == 0 &&
	          a.set.under_argb == 0xff123456u,
	      "or the first color, as it is when chosen");
	a.ed.color[0] = 0;
	scene_build(&sc, &a);
	CHECK(drawn_on(is_fill, 0xff123456u) == 1,
	      "which stays when another is picked");
}

static const struct sc_shape *tip_edge(int x, int y, int w, int h) {
	for (int i = 0; i < sc.ns; i++)
		if (sc.s[i].kind == SC_RECT && sc.s[i].fill.tone == TONE_TEXT &&
		    sc.s[i].r.x == x && sc.s[i].r.y == y && sc.s[i].r.w == w &&
		    sc.s[i].r.h == h)
			return &sc.s[i];
	return NULL;
}

static void test_tip(void) {
	const struct sc_shape *s;
	struct rect box[SCENE_LAYERS];
	int z, ox, oy, nl, moved;

	fresh(16, 16);
	a.set.grid = 0;
	scene_build(&sc, &a);
	s = drawn(SCENE_CANVAS);
	z = a.zoom;
	ox = s->ix;
	oy = s->iy;
	CHECK(count_color(TONE_TEXT, z, 1) == 0,
	      "no outline while the pointer is away");
	nl = sc.nl;
	for (int l = 0; l < nl; l++)
		box[l] = sc.l[l].box;
	a.hover = 1;
	a.hx = ox + 5 * z + z / 2;
	a.hy = oy + 6 * z + 1;
	scene_build(&sc, &a);
	moved = 0;
	for (int l = 0; l < nl && sc.nl == nl; l++)
		moved += memcmp(&box[l], &sc.l[l].box, sizeof(box[l])) != 0;
	CHECK(sc.nl == nl && moved == 1,
	      "the other layers keep their place under the outline");
	CHECK(tip_edge(ox + 5 * z, oy + 6 * z, z, 1) &&
	          tip_edge(ox + 5 * z, oy + 7 * z - 1, z, 1) &&
	          tip_edge(ox + 5 * z, oy + 6 * z, 1, z) &&
	          tip_edge(ox + 6 * z - 1, oy + 6 * z, 1, z),
	      "the pixel under the pointer is outlined inside");
	a.ed.size = 3;
	scene_build(&sc, &a);
	CHECK(tip_edge(ox + 4 * z, oy + 5 * z, 3 * z, 1) &&
	          tip_edge(ox + 4 * z, oy + 8 * z - 1, 3 * z, 1) &&
	          count_color(TONE_TEXT, 1, 3 * z) == 2,
	      "a bigger brush is outlined around the pointer");
	a.ed.brush = BRUSH_ROUND;
	a.ed.size = 5;
	scene_build(&sc, &a);
	CHECK(count_color(TONE_TEXT, 3 * z, 1) == 2 &&
	          count_color(TONE_TEXT, 1, 3 * z) == 2 &&
	          count_color(TONE_TEXT, z, 1) == 4,
	      "a round one by its steps");
	app_act(&a, ACT_TOOL_FILL, 1);
	scene_build(&sc, &a);
	CHECK(count_color(TONE_TEXT, z, 1) == 2 &&
	          count_color(TONE_TEXT, 3 * z, 1) == 0,
	      "a tool without a brush outlines one pixel");
	a.hx = 0;
	scene_build(&sc, &a);
	CHECK(count_color(TONE_TEXT, z, 1) == 0, "away from the canvas, none");
}

static void test_states(void) {
	fresh(16, 16);
	app_dialogs(&a, 0);
	app_act(&a, ACT_OPEN, 1);
	scene_build(&sc, &a);
	CHECK(row_has(ROWS - 1, "no file dialog"),
	      "the status line says why open did nothing");
	a.menu = MENU_FILE;
	scene_build(&sc, &a);
	{
		const struct item *it = NULL;

		for (int i = 0; i < a.nit; i++)
			if (a.it[i].kind == IT_ENTRY && a.it[i].act == ACT_OPEN)
				it = &a.it[i];
		CHECK(it && sc.cell[it->r.y * COLS + it->r.x + 3].attr == SC_DIM,
		      "an entry that cannot run is dim");
	}
}

int main(void) {
	th = theme_new();
	if (!th || theme_parse(th, theme_text, sizeof(theme_text) - 1) < 0)
		return 1;
	scene_init(&sc);
	test_basic();
	test_full();
	test_overlays();
	test_preview();
	test_under();
	test_tip();
	test_states();
	scene_free(&sc);
	app_free(&a);
	free(th);
	return test_summary();
}
