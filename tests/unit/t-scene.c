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
                                 "surface = 202020\n";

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

static int checkers_under(void) {
	int n = 0;

	for (int i = 0; i + 1 < sc.ns; i++) {
		const struct sc_shape *c = &sc.s[i], *d = &sc.s[i + 1];
		struct rect box = d->r;

		if (c->kind != SC_DRAW || c->image != SCENE_CHECKER ||
		    d->kind != SC_DRAW || d->image != SCENE_CANVAS ||
		    c->scale != SCENE_CHECKER_PX * SCENE_UNIT || c->ix != c->r.x ||
		    c->iy != c->r.y)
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
	CHECK(checkers_under() == 2,
	      "the canvas and the preview sit on a checker, so a color like the "
	      "panel shows");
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
	a.grid = 1;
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
		     sc.s[i].fill.tone == TONE_BORDER &&
		     (sc.s[i].r.w == 1 || sc.s[i].r.h == 1);
	return n;
}

static void test_overlays(void) {
	const struct sc_shape *s;

	fresh(16, 16);
	a.grid = 1;
	scene_build(&sc, &a);
	CHECK(a.zoom >= 4 && grid_lines() == 30,
	      "the pixel grid draws a line between pixels");
	a.zoom = 2;
	a.fit = 0;
	scene_build(&sc, &a);
	CHECK(grid_lines() == 0, "the grid hides when the pixels are too small");
	a.grid = 0;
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
	test_states();
	scene_free(&sc);
	app_free(&a);
	free(th);
	return test_summary();
}
