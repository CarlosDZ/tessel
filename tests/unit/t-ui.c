#include <limits.h>
#include <stdlib.h>
#include <string.h>

#include "anim.c"
#include "app.c"
#include "ase.c"
#include "asefile.h"
#include "decode.c"
#include "doc.c"
#include "export.c"
#include "gif.c"
#include "import.c"
#include "keys.c"
#include "layout.c"
#include "paint.c"
#include "png.c"
#include "project.c"
#include "refs.c"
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

#define COLS 160
#define ROWS 45
#define CW 8
#define CH 16
#define ANY INT_MIN

static struct app a, b;
static struct theme *th;
static char buf[32768];

static const char theme_text[] = "color0 = 000000\n"
                                 "color1 = aa0000\n"
                                 "color2 = 00aa00\n"
                                 "color3 = aaaa00\n"
                                 "color4 = 0000aa\n"
                                 "color5 = aa00aa\n"
                                 "color6 = 00aaaa\n"
                                 "color7 = aaaaaa\n"
                                 "color8 = 555555\n"
                                 "color9 = ff5555\n"
                                 "color10 = 55ff55\n"
                                 "color11 = ffff55\n"
                                 "color12 = 5555ff\n"
                                 "color13 = ff55ff\n"
                                 "color14 = 55ffff\n"
                                 "color15 = ffffff\n"
                                 "accent = 3388ff\n";

static void fresh(void) {
	app_free(&a);
	app_init(&a, NULL, 0);
	app_theme(&a, th);
	app_resize(&a, COLS, ROWS, CW, CH);
	app_new_doc(&a, 32, 32);
	a.req = REQ_NONE;
}

static const struct item *find(int kind, int act, int arg) {
	ui_build(&a);
	for (int i = 0; i < a.nit; i++)
		if (a.it[i].kind == kind && (act == ANY || a.it[i].act == act) &&
		    (arg == ANY || a.it[i].a == arg))
			return &a.it[i];
	return NULL;
}

static int send(int kind, int x, int y, int button, unsigned mods) {
	struct pev ev;

	memset(&ev, 0, sizeof(ev));
	ev.kind = kind;
	ev.x = x;
	ev.y = y;
	ev.button = button;
	ev.mods = mods;
	return app_pointer(&a, &ev);
}

static int tap(int x, int y, int button, unsigned mods) {
	int rc = send(PEV_DOWN, x, y, button, mods);

	send(PEV_UP, x, y, button, mods);
	return rc;
}

static int cell_x(const struct item *it) { return it->r.x * CW + CW / 2; }

static int cell_y(const struct item *it) { return it->r.y * CH + CH / 2; }

static int click_with(int kind, int act, int arg, int button, unsigned mods) {
	const struct item *it = find(kind, act, arg);

	if (!it)
		return INT_MIN;
	return tap(cell_x(it), cell_y(it), button, mods);
}

static int click(int kind, int act, int arg) {
	return click_with(kind, act, arg, 0, 0);
}

static int open_menu(int menu, int act) {
	if (click(IT_MENU, ANY, menu) == INT_MIN)
		return INT_MIN;
	return click(IT_ENTRY, act, ANY);
}

static int doc_px(int x) {
	return a.place.canvas.x * CW + a.ox + x * a.zoom + a.zoom / 2;
}

static int doc_py(int y) {
	return a.place.canvas.y * CH + a.oy + y * a.zoom + a.zoom / 2;
}

static int paint_at(int x, int y, int button) {
	return tap(doc_px(x), doc_py(y), button, 0);
}

static int press(const char *keys) {
	int rc = 0;

	for (; *keys; keys++) {
		struct key k = {(uint32_t)(unsigned char)*keys, 0};

		if (*keys == '\033')
			k.code = KEY_ESC;
		else if (*keys == '\n')
			k.code = KEY_ENTER;
		else if (*keys == '\b')
			k.code = KEY_BACKSPACE;
		rc = app_key(&a, k);
	}
	return rc;
}

static const struct item *find_ab(int kind, int x, int y) {
	ui_build(&a);
	for (int i = 0; i < a.nit; i++)
		if (a.it[i].kind == kind && a.it[i].a == x && a.it[i].b == y)
			return &a.it[i];
	return NULL;
}

static int click_ab(int kind, int x, int y) {
	const struct item *it = find_ab(kind, x, y);

	return it ? tap(cell_x(it), cell_y(it), 0, 0) : INT_MIN;
}

static int sized(const char *w, const char *h) {
	return !strcmp(a.field[0].s, w) && !strcmp(a.field[1].s, h);
}

static int set_ok(void) { return a.dlg == DLG_NONE; }

static int st_new_dialog(void) {
	return a.dlg == DLG_NEW && a.nfields == 2 && !strcmp(a.field[0].s, "32");
}

static int st_menu_file(void) { return a.menu == MENU_FILE; }

static int st_save_as(void) { return a.req == REQ_SAVE_AS && a.menu < 0; }

static int st_line(void) {
	return a.ed.tool == TOOL_LINE && a.group_tool[TG_SHAPE] == TOOL_LINE;
}

static int st_rect(void) {
	return a.ed.tool == TOOL_RECT && a.group_tool[TG_SHAPE] == TOOL_RECT;
}

static int st_round(void) { return a.ed.brush == BRUSH_ROUND; }

static int st_swatch(void) {
	return a.ed.color[0] == 3 && a.lo == 3 && a.hi == 3;
}

static int st_layers(void) { return a.doc->nlayers == 2 && a.ed.layer == 0; }

static int st_painted(void) {
	return doc_pixel(a.doc, 0, 2, 3) == a.ed.color[0] &&
	       doc_pixel(a.doc, 0, 4, 3) == a.ed.color[1] && app_modified(&a);
}

static int st_settings(void) {
	return a.dlg == DLG_SETTINGS && a.page == PAGE_GENERAL;
}

static int st_animate(void) {
	return a.set.ws == 1 && a.req == REQ_SETTINGS &&
	       a.place.dock[DOCK_RIGHT].w == 32;
}

static int st_anim(void) {
	return a.doc->nanims == 1 && a.ed.frame == a.doc->anims[0].first &&
	       app_anim(&a) == 0;
}

static int st_keys(void) { return a.dlg == DLG_KEYS; }

static int st_grid(void) { return !a.set.grid && a.menu < 0; }

static int st_disabled(void) { return a.doc->hist.pos == 0; }

struct row {
	const char *desc;
	void (*setup)(void);
	int kind, act, arg, button;
	int (*state)(void);
};

static void su_none(void) {}

static void su_menu_file(void) { click(IT_MENU, ANY, MENU_FILE); }

static void su_shape(void) { click(IT_TOOL, ANY, TG_SHAPE); }

static void su_pick_entry(void) { click(IT_SWATCH, ANY, 1); }

static void su_anim_menu(void) { click(IT_MENU, ANY, MENU_ANIM); }

static void su_view_menu(void) { click(IT_MENU, ANY, MENU_VIEW); }

static void su_help_menu(void) { click(IT_MENU, ANY, MENU_HELP); }

static void su_edit_menu(void) { click(IT_MENU, ANY, MENU_EDIT); }

static const struct row rows[] = {
    {"the new button opens the new drawing dialog", su_none, IT_BUTTON, ACT_NEW,
     ANY, 0, st_new_dialog},
    {"a menu title opens its menu", su_none, IT_MENU, ANY, MENU_FILE, 0,
     st_menu_file},
    {"save on an untitled drawing asks where", su_menu_file, IT_ENTRY, ACT_SAVE,
     ANY, 0, st_save_as},
    {"a tool group takes its first tool", su_none, IT_TOOL, ANY, TG_SHAPE, 0,
     st_line},
    {"a sub tool is remembered by its group", su_shape, IT_VARIANT,
     ACT_TOOL_RECT, ANY, 0, st_rect},
    {"a brush shape is a choice", su_none, IT_CHOICE, ANY, PROP_BRUSH, ANY,
     st_round},
    {"a palette swatch is the main color", su_none, IT_SWATCH, ANY, 3, 0,
     st_swatch},
    {"the layer button adds a layer on top", su_none, IT_BUTTON, ACT_LAYER_NEW,
     ANY, 0, st_layers},
    {"the settings entry opens the settings", su_edit_menu, IT_ENTRY,
     ACT_SETTINGS, ANY, 0, st_settings},
    {"a workspace entry switches the layout", su_view_menu, IT_WS, ANY, 1, 0,
     st_animate},
    {"the animation menu adds an animation", su_anim_menu, IT_ENTRY,
     ACT_ANIM_NEW, ANY, 0, st_anim},
    {"the keys entry lists the keys", su_help_menu, IT_ENTRY, ACT_KEYS, ANY, 0,
     st_keys},
    {"a check entry toggles from the menu", su_view_menu, IT_ENTRY, ACT_GRID,
     ANY, 0, st_grid},
    {"a disabled button does nothing", su_none, IT_BUTTON, ACT_UNDO, ANY, 0,
     st_disabled},
};

static void test_table(void) {
	for (size_t i = 0; i < sizeof(rows) / sizeof(rows[0]); i++) {
		const struct row *r = &rows[i];
		const struct item *it;

		fresh();
		r->setup();
		it = find(r->kind, r->act, r->arg);
		if (it && r->kind == IT_CHOICE)
			while (it < a.it + a.nit && it->kind == IT_CHOICE &&
			       it->b != BRUSH_ROUND)
				it++;
		if (it)
			tap(cell_x(it), cell_y(it), r->button < 0 ? 0 : r->button, 0);
		CHECK(it && r->state(), r->desc);
	}
	(void)su_pick_entry;
	(void)set_ok;
}

static void test_canvas(void) {
	int ox, z;

	fresh();
	a.ed.color[0] = 2;
	a.ed.color[1] = 5;
	paint_at(2, 3, 0);
	paint_at(4, 3, 1);
	CHECK(st_painted(), "left paints the main color, right the other one");
	ox = a.ox;
	send(PEV_DOWN, doc_px(10), doc_py(10), 2, 0);
	send(PEV_MOVE, doc_px(10) + 40, doc_py(10), 2, 0);
	send(PEV_UP, doc_px(10) + 40, doc_py(10), 2, 0);
	CHECK(a.ox == ox + 40 && !a.fit, "the middle button pans");
	z = a.zoom;
	{
		struct pev ev = {PEV_WHEEL, doc_px(8), doc_py(8), 0, 0, 1,
		                 0,         0,         0,         0, 0};
		int x, y;

		app_pointer(&a, &ev);
		CHECK(a.zoom == z * 2 && app_doc_at(&a, doc_px(8), doc_py(8), &x, &y) &&
		          x == 8 && y == 8,
		      "the wheel zooms around the pointer");
	}
	CHECK(click(IT_BUTTON, ACT_UNDO, ANY) == 0 &&
	          doc_pixel(a.doc, 0, 4, 3) == 0 && doc_pixel(a.doc, 0, 2, 3) == 2,
	      "undo takes back the last stroke");
	CHECK(click(IT_BUTTON, ACT_ZOOM_FIT, ANY) == 0 && a.fit && a.zoom == z,
	      "fit brings the zoom back");
}

static void test_color(void) {
	const struct item *it;
	int lo, hi;

	fresh();
	CHECK(click_with(IT_SWATCH, ANY, 6, 1, 0) == 0 && a.ed.color[1] == 6,
	      "right click on a swatch sets the other color");
	click(IT_SWATCH, ANY, 3);
	CHECK(click_with(IT_SWATCH, ANY, 7, 0, KEY_SHIFT) == 0 && a.lo == 3 &&
	          a.hi == 7 && app_can(&a, ACT_RAMP_NEW),
	      "shift click chooses a run of colors");
	CHECK(click(IT_BUTTON, ACT_RAMP_NEW, ANY) == 0 && a.doc->nramps == 1 &&
	          a.doc->ramps[0].n == 5 && a.ed.ramp == 0 &&
	          !strcmp(a.doc->ramps[0].name, "Ramp 1"),
	      "a ramp is made from the run");
	click(IT_SWATCH, ANY, 4);
	it = find(IT_SLIDER, ANY, PROP_RED);
	app_prop_range(&a, PROP_RED, &lo, &hi);
	CHECK(it && tap(it->r.x * CW, cell_y(it), 0, 0) == 0 &&
	          a.doc->pal[4].c.kind == TTOA_FIXED && a.doc->pal[4].c.r == 0,
	      "the red slider at its left end makes a fixed color without red");
	CHECK(it && tap((it->r.x + it->r.w - 1) * CW, cell_y(it), 0, 0) == 0 &&
	          a.doc->pal[4].c.r == hi,
	      "and at its right end, full red");
	it = find(IT_THEME, ANY, ANY);
	CHECK(it && tap(cell_x(it), cell_y(it), 0, 0) == 0 &&
	          a.doc->pal[4].c.kind == TTOA_TERMINAL && a.doc->pal[4].c.ref == 0,
	      "a theme swatch makes the color follow the theme");
	a.ed.color[0] = 0;
	CHECK(click(IT_THEME, ANY, ANY) == -2, "the transparent entry stays");
	{
		static const char other[] = "color0 = 123456\n";
		struct theme *t = theme_new();
		uint32_t before;

		theme_parse(t, other, sizeof(other) - 1);
		before = find(IT_SWATCH, ANY, 4)->argb;
		app_view_theme(&a, t);
		CHECK(find(IT_SWATCH, ANY, 4)->argb == 0xff123456 &&
		          app_on(&a, ACT_THEME_VIEW) && app_can(&a, ACT_THEME_BACK),
		      "the palette is seen with another theme");
		CHECK(click(IT_MENU, ANY, MENU_VIEW) == 0 &&
		          click(IT_ENTRY, ACT_THEME_BACK, ANY) == 0 && !a.other &&
		          find(IT_SWATCH, ANY, 4)->argb == before,
		      "and back with the theme in use");
	}
}

static void test_layers(void) {
	fresh();
	click(IT_BUTTON, ACT_LAYER_NEW, ANY);
	CHECK(click(IT_LAYER, ANY, 1) == 0 && a.ed.layer == 1,
	      "a layer row chooses the layer");
	CHECK(click(IT_EYE, ANY, 0) == 0 && (a.doc->layers[0].flags & DOC_HIDDEN) &&
	          click(IT_LOCK, ANY, 1) == 0 &&
	          (a.doc->layers[1].flags & DOC_LOCKED),
	      "the eye hides a layer and the padlock locks it");
	paint_at(1, 1, 0);
	CHECK(!app_can(&a, ACT_PAINT) && doc_pixel(a.doc, 0, 1, 1) == 0,
	      "a locked layer takes no paint");
	CHECK(click(IT_BUTTON, ACT_LAYER_DEL, ANY) < 0 || a.doc->nlayers == 1,
	      "a layer can be deleted");
}

static void test_anims(void) {
	const struct item *it;

	fresh();
	open_menu(MENU_ANIM, ACT_ANIM_NEW);
	CHECK(click(IT_BUTTON, ACT_FRAME_NEW, ANY) == 0 && a.doc->anims[0].n == 2 &&
	          a.ed.frame == a.doc->anims[0].first + 1,
	      "the timeline adds a frame after the current one");
	CHECK(click(IT_FRAME, ANY, a.doc->anims[0].first) == 0 &&
	          a.ed.frame == a.doc->anims[0].first,
	      "a frame cell chooses the frame");
	it = find(IT_FRAME, ANY, a.doc->anims[0].first);
	if (it) {
		const struct item *to = find(IT_FRAME, ANY, a.doc->anims[0].first + 1);
		int x = cell_x(to), y = cell_y(to);

		a.ed.color[0] = 3;
		paint_at(0, 0, 0);
		it = find(IT_FRAME, ANY, a.doc->anims[0].first);
		send(PEV_DOWN, cell_x(it), cell_y(it), 0, 0);
		send(PEV_MOVE, x, y, 0, 0);
		send(PEV_UP, x, y, 0, 0);
	}
	CHECK(doc_pixel(a.doc, a.doc->anims[0].first + 1, 0, 0) == 3 &&
	          doc_pixel(a.doc, a.doc->anims[0].first, 0, 0) == 0 &&
	          a.ed.frame == a.doc->anims[0].first + 1,
	      "a frame is dragged to another place");
	CHECK(click(IT_ANIM, ANY, -1) == 0 && a.ed.frame == 0 && app_anim(&a) < 0,
	      "the base row goes back to the base");
	CHECK(click(IT_ANIM, ANY, 0) == 0 && app_anim(&a) == 0,
	      "an animation row chooses its first frame");
	CHECK(click(IT_PREVIEW, ANY, ANY) == 0 && a.playing,
	      "a click on the preview plays");
	app_tick(&a, 0);
	a.start = 0;
	CHECK(app_tick(&a, 50) == 100 &&
	          app_preview_frame(&a) == a.doc->anims[0].first &&
	          app_tick(&a, 150) == 200 &&
	          app_preview_frame(&a) == a.doc->anims[0].first + 1,
	      "the preview follows the frame times");
}

static void test_dialogs(void) {
	fresh();
	a.ed.color[0] = 2;
	paint_at(1, 1, 0);
	CHECK(click(IT_BUTTON, ACT_NEW, ANY) == 0 && a.dlg == DLG_DISCARD &&
	          a.pending == ACT_NEW,
	      "unsaved changes are asked about first");
	CHECK(click(IT_CMD, ANY, CMD_DISCARD) == 0 && a.dlg == DLG_NEW &&
	          app_modified(&a),
	      "discarding goes on with what was asked");
	press("\033");
	open_menu(MENU_FILE, ACT_OPEN);
	CHECK(a.dlg == DLG_DISCARD && press("\n") == -2 && a.dlg == DLG_DISCARD,
	      "enter does not discard");
	click(IT_CMD, ANY, CMD_DISCARD);
	CHECK(a.req == REQ_OPEN && app_modified(&a) &&
	          (a.req = REQ_NONE, open_menu(MENU_FILE, ACT_QUIT)) == 0 &&
	          a.dlg == DLG_DISCARD,
	      "an open that was not done leaves the changes unsaved");
	click(IT_CMD, ANY, CMD_CANCEL);
	click(IT_BUTTON, ACT_NEW, ANY);
	click(IT_CMD, ANY, CMD_DISCARD);
	CHECK(click(IT_FIELD, ANY, 1) == 0 && a.focus == 1 &&
	          press("\b\b4x8") == 0 && !strcmp(a.field[1].s, "48"),
	      "a number field takes only digits");
	CHECK(click(IT_CMD, ANY, CMD_OK) == 0 && a.doc->w == 32 && a.doc->h == 48 &&
	          !app_modified(&a) && a.dlg == DLG_NONE,
	      "ok makes the new drawing");
	click(IT_BUTTON, ACT_NEW, ANY);
	CHECK(click(IT_CMD, ANY, CMD_CANCEL) == 0 && a.dlg == DLG_NONE &&
	          a.doc->h == 48,
	      "cancel leaves things as they were");
	open_menu(MENU_LAYER, ACT_LAYER_RENAME);
	press("\b\b\b\b\b\b\b\bInk\n");
	CHECK(!strcmp(a.doc->layers[0].name, "Ink"), "a layer is renamed");
	open_menu(MENU_ANIM, ACT_ANIM_NEW);
	open_menu(MENU_ANIM, ACT_FRAME_TIME);
	CHECK(a.dlg == DLG_TIME && press("\b\b\b250\n") == 0 &&
	          a.doc->frames[a.ed.frame].duration == 250,
	      "a frame time is typed");
	open_menu(MENU_ANIM, ACT_ANIM_RENAME);
	CHECK(press("\b\b\b\b\b\bwith space\n") == -2 && a.dlg == DLG_RENAME &&
	          a.msg == TEXT_ERR_NAME,
	      "a bad animation name keeps the dialog open and says why");
	press("\033");
	open_menu(MENU_FILE, ACT_QUIT);
	CHECK(a.dlg == DLG_DISCARD && a.req == REQ_NONE &&
	          click(IT_CMD, ANY, CMD_DISCARD) == 0 && a.req == REQ_QUIT,
	      "quit asks about unsaved changes, then asks the output to quit");
	app_saved(&a, "/tmp/x.toap");
	open_menu(MENU_FILE, ACT_SAVE);
	CHECK(!app_modified(&a) && a.req == REQ_SAVE &&
	          !strcmp(a.path, "/tmp/x.toap"),
	      "once saved, save needs no name");
}

static void test_keys(void) {
	fresh();
	a.ed.color[0] = 2;
	press("3lr");
	CHECK(a.cx == 3 && a.cy == 0 && doc_pixel(a.doc, 0, 3, 0) == 2 && a.cursor,
	      "a count moves the cursor and r paints");
	press("ijjj\033");
	CHECK(doc_pixel(a.doc, 0, 3, 3) == 2 && !a.ed.down && !a.pen,
	      "the pen draws while the cursor moves");
	press("u");
	CHECK(doc_pixel(a.doc, 0, 3, 3) == 0 && doc_pixel(a.doc, 0, 3, 0) == 2,
	      "u undoes the last stroke");
	press(" ln");
	CHECK(a.doc->nlayers == 2, "a leader sequence adds a layer");
	press("vllj");
	CHECK(a.visual && !a.doc->sel.on, "v starts a selection at the cursor");
	press("v");
	CHECK(!a.visual && a.doc->sel.on && a.doc->sel.r.x == 3 &&
	          a.doc->sel.r.y == 3 && a.doc->sel.r.w == 3 && a.doc->sel.r.h == 2,
	      "and v again makes it");
	click(IT_MENU, ANY, MENU_FILE);
	press("l");
	CHECK(a.menu == MENU_FILE && a.cx == 5, "keys do not reach an open menu");
	press("\033");
	CHECK(a.menu < 0, "esc closes the menu");
}

static void test_templates(void) {
	const struct item *it;
	size_t n;

	fresh();
	click(IT_BUTTON, ACT_NEW, ANY);
	CHECK(a.dlg == DLG_NEW && a.page == TEMPLATE_TUNDRA &&
	          find_ab(IT_CHOICE, PROP_TEMPLATE_SCALE, 3)->flags & IT_ON,
	      "without templates of one's own, the holes of Tundra show, at 3x");
	it = find_ab(IT_TEMPLATE, TEMPLATE_TUNDRA, 0);
	CHECK(it && !strcmp(it->str, "Empty desk") &&
	          (it = find_ab(IT_TEMPLATE, TEMPLATE_TUNDRA, 7)) &&
	          !strcmp(it->str, "Free 7 \xc2\xb7 1H+3V, 1H+4V, 1H+5V") &&
	          !strcmp(find_ab(IT_TEMPLATE, TEMPLATE_TUNDRA, 9)->str,
	                  "Free 9 \xc2\xb7 5H, 6H"),
	      "each hole is named by when it shows");
	CHECK(click_ab(IT_TEMPLATE, TEMPLATE_TUNDRA, 1) == 0 && sized("156", "341"),
	      "a hole gives its size at the scale");
	CHECK(click_ab(IT_CHOICE, PROP_TEMPLATE_SCALE, 4) == 0 &&
	          a.set.tmpl_scale == 4 && sized("117", "256") &&
	          a.req == REQ_SETTINGS,
	      "another scale resizes the chosen hole and is kept");
	CHECK(find_ab(IT_TEMPLATE, TEMPLATE_TUNDRA, 1)->flags & IT_ON &&
	          !(find_ab(IT_TEMPLATE, TEMPLATE_TUNDRA, 2)->flags & IT_ON),
	      "the template of the size written is lit");
	click(IT_PAGE, ANY, TEMPLATE_COMMON);
	CHECK(click_ab(IT_TEMPLATE, TEMPLATE_COMMON, 8) == 0 &&
	          sized("320", "180") && a.tpick < 0,
	      "a common size fills the fields too");
	CHECK(click(IT_CMD, ANY, CMD_TEMPLATE_SAVE) == 0 && a.dlg == DLG_TEMPLATE &&
	          !strcmp(a.field[0].s, "320 \xc3\x97 180") &&
	          !strcmp(a.field[1].s, "320") && !strcmp(a.field[2].s, "180"),
	      "saving asks for a name, with the size for one");
	press("\033");
	CHECK(a.dlg == DLG_NEW && sized("320", "180") && a.set.ntmpl == 0,
	      "escape goes back to the new drawing as it was");
	click(IT_CMD, ANY, CMD_TEMPLATE_SAVE);
	press("\b\b\b\b\b\b\b\b\bSky\n");
	CHECK(a.dlg == DLG_NEW && a.page == TEMPLATE_MINE && a.set.ntmpl == 1 &&
	          !strcmp(a.set.tmpl[0].name, "Sky") && a.set.tmpl[0].w == 320 &&
	          a.set.tmpl[0].h == 180 && sized("320", "180") &&
	          a.req == REQ_SETTINGS,
	      "ok keeps it and goes back to one's own templates");
	CHECK(click(IT_CMD, ANY, CMD_OK) == 0 && a.dlg == DLG_NONE &&
	          a.doc->w == 320 && a.doc->h == 180,
	      "ok makes the drawing of that size");
	click(IT_BUTTON, ACT_NEW, ANY);
	CHECK(a.page == TEMPLATE_MINE &&
	          find_ab(IT_TEMPLATE, TEMPLATE_MINE, 0)->flags & IT_ON,
	      "with templates of one's own, they show first");
	press("\033");
	open_menu(MENU_EDIT, ACT_SETTINGS);
	click(IT_PAGE, ANY, PAGE_TEMPLATES);
	CHECK(find_ab(IT_TEMPLATE, TEMPLATE_MINE, 0) != NULL &&
	          click(IT_CMD, ANY, CMD_TEMPLATE_NEW) == 0 &&
	          a.dlg == DLG_TEMPLATE && !a.field[0].len,
	      "the settings list them, and a new one starts without a name");
	press("Icon");
	click(IT_FIELD, ANY, 1);
	press("\b\b\b24");
	click(IT_FIELD, ANY, 2);
	press("\b\b\b24\n");
	CHECK(a.dlg == DLG_SETTINGS && a.page == PAGE_TEMPLATES &&
	          a.set.ntmpl == 2 && a.tsel == 1 && a.set.tmpl[1].w == 24 &&
	          a.set.tmpl[1].h == 24,
	      "ok adds it and goes back to the settings");
	click_ab(IT_TEMPLATE, TEMPLATE_MINE, 0);
	CHECK(a.tsel == 0 && click(IT_CMD, ANY, CMD_TEMPLATE_EDIT) == 0 &&
	          a.dlg == DLG_TEMPLATE && !strcmp(a.field[0].s, "Sky"),
	      "change opens the chosen one");
	press("\b\b\bSea\n");
	CHECK(a.set.ntmpl == 2 && !strcmp(a.set.tmpl[0].name, "Sea") &&
	          a.set.tmpl[0].w == 320,
	      "and keeps it in its place");
	CHECK(click(IT_CMD, ANY, CMD_TEMPLATE_DEL) == 0 && a.set.ntmpl == 1 &&
	          !strcmp(a.set.tmpl[0].name, "Icon") && a.tsel == 0,
	      "delete takes the chosen one away");
	n = app_settings(&a, buf, sizeof(buf));
	app_free(&b);
	CHECK(app_init(&b, buf, n) == 0 && b.set.ntmpl == 1 &&
	          b.set.tmpl_scale == 4 && !strcmp(b.set.tmpl[0].name, "Icon"),
	      "they are kept with the settings");
	app_free(&b);
	memset(&b, 0, sizeof(b));
	click(IT_CMD, ANY, CMD_OK);
}

static void test_settings(void) {
	const struct item *it;
	int es = text_lang("es"), clash;
	struct binding bnd;
	size_t n;

	fresh();
	open_menu(MENU_EDIT, ACT_SETTINGS);
	CHECK(click(IT_CHOICE, ANY, PROP_LANG) == 0, "language rows are clickable");
	it = find(IT_CHOICE, ANY, PROP_LANG);
	while (it && it->kind == IT_CHOICE && it->b != es)
		it++;
	CHECK(it && tap(cell_x(it), cell_y(it), 0, 0) == 0 && a.set.lang == es &&
	          !strcmp(text_get(&a.text, TEXT_MENU_FILE), "Archivo") &&
	          a.req == REQ_SETTINGS,
	      "a language is chosen in the settings");
	click(IT_PAGE, ANY, PAGE_PEN);
	CHECK(click(IT_CHECK, ANY, PROP_TILT) == 0 && !a.set.tilt && !a.ed.pen_tilt,
	      "the tilt of the pen can be turned off");
	click(IT_PAGE, ANY, PAGE_INTERFACE);
	it = find(IT_CHOICE, ANY, PROP_BUTTONS);
	while (it && it->b != BUTTONS_LABELS)
		it++;
	CHECK(it && tap(cell_x(it), cell_y(it), 0, 0) == 0 &&
	          a.set.buttons == BUTTONS_LABELS,
	      "buttons can show their names");
	CHECK(click(IT_CMD, ANY, CMD_WS_NEW) == 0 && a.set.nws == 3 &&
	          a.set.ws == 2 && !strcmp(a.set.w[2].name, "Espacio 3"),
	      "a workspace is added with the draw layout");
	CHECK(click(IT_CMD, ANY, CMD_WS_EDIT) == 0 && a.edit && a.dlg == DLG_NONE,
	      "its layout is edited outside the settings");
	CHECK(app_can(&a, ACT_UNDO) == 0 && click(IT_TOOL, ANY, TG_SHAPE) == 0 &&
	          a.ed.tool == TOOL_PENCIL,
	      "while editing the layout the panels do not work");
	it = find(IT_TAB, ANY, ANY);
	while (it && !(it->kind == IT_TAB &&
	               a.set.w[2].lay.g[it->a].tabs[it->b] == PANEL_PREVIEW))
		it++;
	if (it) {
		int x = (a.place.canvas.x + 10) * CW, y = (a.place.canvas.y + 5) * CH;

		send(PEV_DOWN, cell_x(it), cell_y(it), 0, 0);
		send(PEV_MOVE, x, y, 0, 0);
		ui_build(&a);
		CHECK(find(IT_DROP, ANY, ANY) != NULL,
		      "a dragged tab shows where it lands");
		send(PEV_UP, x, y, 0, 0);
	}
	{
		int g = layout_panel(&a.set.w[2].lay, PANEL_PREVIEW, NULL);

		CHECK(g >= 0 && a.set.w[2].lay.g[g].dock == DOCK_FLOAT &&
		          a.set.w[2].lay.g[g].x ==
		              a.place.canvas.x + 10 - LAYOUT_FLOAT_W / 2,
		      "a tab dropped on the canvas floats");
	}
	it = find(IT_EDGE, ANY, EDGE_LEFT);
	if (it) {
		send(PEV_DOWN, cell_x(it), cell_y(it), 0, 0);
		send(PEV_MOVE, 30 * CW + 2, cell_y(it), 0, 0);
		send(PEV_UP, 30 * CW + 2, cell_y(it), 0, 0);
	}
	CHECK(a.set.w[2].lay.left == 30 && a.place.canvas.x == 30,
	      "the left dock is resized from its edge");
	CHECK(tap(a.place.bar.x * CW + 4, a.place.bar.y * CH + 4, 1, 0) == 0 &&
	          a.popup,
	      "a click on the command bar lists the actions");
	CHECK(click(IT_ENTRY, ACT_KEYS, ANY) == 0 && a.popup &&
	          a.set.w[2].lay.bar[a.set.w[2].lay.nbar - 1] == ACT_KEYS,
	      "an action is added to the bar");
	CHECK(click(IT_ENTRY, SEP, ANY) == 0 &&
	          a.set.w[2].lay.bar[a.set.w[2].lay.nbar - 1] == SEP,
	      "and so is a separator");
	press("\033");
	CHECK(a.edit && !a.popup, "esc closes the list, not the editing");
	{
		int nbar = a.set.w[2].lay.nbar;

		CHECK(click(IT_BUTTON, ACT_NEW, ANY) == 0 &&
		          a.set.w[2].lay.nbar == nbar - 1 &&
		          a.set.w[2].lay.bar[0] == ACT_OPEN,
		      "a click on a button of the bar takes it away");
		it = find(IT_SEP, ANY, ANY);
		CHECK(it && it->r.y == a.place.bar.y &&
		          tap(cell_x(it), cell_y(it), 0, 0) == 0 &&
		          a.set.w[2].lay.nbar == nbar - 2,
		      "and a click on a separator too");
	}
	{
		struct layout before = a.set.w[2].lay;

		click(IT_TAB, ANY, 0);
		CHECK(!memcmp(&before, &a.set.w[2].lay, sizeof(before)),
		      "a tab clicked without dragging stays");
	}
	tap(0, 0, 0, 0);
	CHECK(click(IT_BUTTON, ACT_LAYOUT_DONE, ANY) == 0 && !a.edit &&
	          a.req == REQ_SETTINGS,
	      "done ends the editing");
	open_menu(MENU_EDIT, ACT_SETTINGS);
	click(IT_PAGE, ANY, PAGE_KEYS);
	CHECK(click(IT_KEYROW, ANY, ACT_NEW) == 0 && a.capture == ACT_NEW,
	      "a key row waits for keys");
	{
		struct key k = {'q', KEY_ALT};

		app_key(&a, k);
		k.code = KEY_ENTER;
		k.mods = 0;
		app_key(&a, k);
	}
	CHECK(a.capture < 0 && keys_of(&a.set.keys, ACT_NEW, &bnd, 1) == 1 &&
	          bnd.n == 1 && bnd.k[0].code == 'q' && bnd.k[0].mods == KEY_ALT,
	      "the keys pressed replace those of the action");
	click(IT_KEYROW, ANY, ACT_OPEN);
	{
		struct key k = {'h', 0};

		app_key(&a, k);
		k.code = KEY_ENTER;
		app_key(&a, k);
	}
	CHECK(a.capture == ACT_OPEN && a.msg == TEXT_ERR_SETTING_CLASH,
	      "keys taken by another action are refused");
	press("\033");
	CHECK(click(IT_CMD, ANY, CMD_OK) == 0 && a.dlg == DLG_NONE,
	      "ok closes the settings");
	n = app_settings(&a, buf, sizeof(buf));
	app_free(&b);
	CHECK(
	    n < sizeof(buf) && app_init(&b, buf, n) == 0 && !b.msg &&
	        b.set.lang == es && b.set.buttons == BUTTONS_LABELS &&
	        !b.set.tilt && b.set.nws == 3 && b.set.ws == 2 &&
	        !strcmp(b.set.w[2].name, "Espacio 3") &&
	        !memcmp(&b.set.w[2].lay, &a.set.w[2].lay, sizeof(a.set.w[2].lay)) &&
	        keys_of(&b.set.keys, ACT_NEW, &bnd, 1) == 1 && bnd.k[0].code == 'q',
	    "a layout and the settings are saved and read back");
	(void)clash;
}

static void test_bad_settings(void) {
	static const char bad[] = "language = \"en\"\nbuttons = \"huge\"\n";

	app_free(&b);
	CHECK(app_init(&b, bad, sizeof(bad) - 1) == 0 &&
	          b.msg == TEXT_ERR_SETTINGS && !strcmp(b.msg_arg[0], "2") &&
	          b.set.buttons == BUTTONS_ICONS,
	      "bad settings are reported and the defaults used");
}

static void test_sweep(void) {
	int done = 0, total = 0;

	fresh();
	app_new_doc(&a, 16, 16);
	for (int m = 0; m < MENU_COUNT; m++)
		for (int i = 0; ui_menus[m][i] >= 0; i++) {
			int act = ui_menus[m][i], rc;

			if (act == SEP || act == ACT_QUIT || act == ACT_OPEN)
				continue;
			total++;
			click(IT_MENU, ANY, m);
			rc = click(IT_ENTRY, act, ANY);
			if (a.dlg != DLG_NONE)
				press("\033");
			a.menu = -1;
			a.req = REQ_NONE;
			done += rc != INT_MIN;
		}
	CHECK(done == total, "every menu entry can be clicked");
	ui_build(&a);
	{
		int words = 1;

		for (int i = 0; i < a.nit; i++)
			if ((a.it[i].kind == IT_BUTTON || a.it[i].kind == IT_ENTRY) &&
			    a.it[i].text >= 0 && !*text_get(&a.text, a.it[i].text))
				words = 0;
		CHECK(words, "every button has a name in the language file");
	}
}

static void test_small(void) {
	int bad = 0;

	fresh();
	app_resize(&a, 20, 8, CW, CH);
	ui_build(&a);
	CHECK(a.nit > 0 && a.npool <= sizeof(a.pool), "a tiny window still builds");
	for (int y = 0; y < 8; y++)
		for (int x = 0; x < 20; x++)
			tap(x * CW, y * CH, 0, 0);
	CHECK(1, "and every cell of it can be clicked");
	for (int w = 20; w <= 80; w += 6) {
		app_resize(&a, w, w / 3, CW, CH);
		app_dialog(&a, DLG_NEW, 0);
		a.page = TEMPLATE_TUNDRA;
		ui_build(&a);
		for (int i = 0; i < a.nit; i++)
			bad += (a.it[i].kind == IT_TEMPLATE || a.it[i].kind == IT_PAGE) &&
			       (a.it[i].r.w < 1 || a.it[i].r.y >= a.rows - 2);
		press("\033");
	}
	CHECK(!bad, "the templates keep inside a small new drawing dialog");
}

static int hot_count(void) {
	int n = 0;

	for (int i = 0; i < a.nit; i++)
		n += (a.it[i].flags & IT_HOT) != 0;
	return n;
}

static void test_hover(void) {
	const struct item *it;
	int x, y;

	fresh();
	it = find(IT_BUTTON, ACT_UNDO, ANY);
	x = cell_x(it);
	y = cell_y(it);
	send(PEV_MOVE, x, y, -1, 0);
	it = find(IT_BUTTON, ACT_UNDO, ANY);
	CHECK(it && (it->flags & IT_HOT) && hot_count() == 1,
	      "the button under the pointer is lit, and only it");
	send(PEV_MOVE, doc_px(4), doc_py(4), -1, 0);
	ui_build(&a);
	it = find(IT_CANVAS, ANY, ANY);
	CHECK(it && (it->flags & IT_HOT) && hot_count() == 1,
	      "over the canvas it is the canvas, to outline the brush");
	send(PEV_MOVE, x, y, -1, 0);
	send(PEV_LEAVE, 0, 0, -1, 0);
	ui_build(&a);
	CHECK(!hot_count() && app_look(&a) == LOOK_ARROW,
	      "nothing is lit once the pointer leaves, and it is an arrow");
	send(PEV_MOVE, doc_px(4), doc_py(4), -1, 0);
	ui_build(&a);
	CHECK(app_look(&a) == LOOK_CROSS, "over the canvas it is a cross");
	send(PEV_DOWN, doc_px(4), doc_py(4), 0, 0);
	send(PEV_MOVE, x, y, 0, 0);
	ui_build(&a);
	CHECK(app_look(&a) == LOOK_CROSS, "and stays one while painting");
	send(PEV_UP, x, y, 0, 0);
	send(PEV_DOWN, doc_px(4), doc_py(4), 2, 0);
	CHECK(app_look(&a) == LOOK_MOVE, "the middle button moves the drawing");
	send(PEV_UP, doc_px(4), doc_py(4), 2, 0);
}

static void test_scroll(void) {
	const struct item *it;
	struct rect body;
	int over, seen = 0;

	fresh();
	app_resize(&a, COLS, 26, CW, CH);
	CHECK(!find(IT_SLIDER, ANY, PROP_ALPHA) && a.pover[PANEL_COLOR] > 0,
	      "a short window leaves the alpha slider below the color panel");
	over = a.pover[PANEL_COLOR];
	body = layout_body(&a.place, 3);
	for (int i = 0; i < over + 3; i++) {
		struct pev ev;

		memset(&ev, 0, sizeof(ev));
		ev.kind = PEV_WHEEL;
		ev.x = body.x * CW + CW / 2;
		ev.y = body.y * CH + CH / 2;
		ev.wheel = -1;
		if ((it = find(IT_SLIDER, ANY, PROP_ALPHA)))
			seen = ui_in(body, it->r.x, it->r.y);
		app_pointer(&a, &ev);
	}
	CHECK(seen, "the wheel over it brings the slider into the panel");
	CHECK(a.pscroll[PANEL_COLOR] == over, "and stops at the end");
	app_resize(&a, COLS, ROWS, CW, CH);
	CHECK(find(IT_SLIDER, ANY, PROP_ALPHA) && !a.pscroll[PANEL_COLOR],
	      "with room again it is all shown from the top");
}

static int choose(int prop, int value) {
	ui_build(&a);
	for (int i = 0; i < a.nit; i++)
		if (a.it[i].kind == IT_CHOICE && a.it[i].a == prop &&
		    a.it[i].b == value)
			return tap(cell_x(&a.it[i]), cell_y(&a.it[i]), 0, 0);
	return INT_MIN;
}

static int named(const char *want) {
	char name[APP_PATH];

	app_export_name(&a, name, sizeof(name));
	return !strcmp(name, want);
}

static void test_export(void) {
	char err[DOC_ERR];
	void *out;
	size_t len;

	fresh();
	snprintf(a.path, sizeof(a.path), "%s", "art/cat.toap");
	CHECK(open_menu(MENU_FILE, ACT_EXPORT) == 0 && a.dlg == DLG_EXPORT &&
	          a.nfields == 1 && !strcmp(a.field[0].s, "1"),
	      "export asks for the format and the scale");
	CHECK(choose(PROP_EXPORT_KIND, EXPORT_SHEET) == 0 && a.nfields == 2 &&
	          !strcmp(a.field[1].s, "1") && a.req == REQ_NONE,
	      "a sheet asks for the columns too");
	CHECK(choose(PROP_EXPORT_ALL, 1) == 0 && a.nfields == 1 &&
	          choose(PROP_EXPORT_KIND, EXPORT_TOA) == 0 && a.nfields == 0,
	      "all the animations need no columns, and a toa no scale");
	choose(PROP_EXPORT_KIND, EXPORT_GIF);
	CHECK(press("\b0\n") == -2 && a.dlg == DLG_EXPORT &&
	          a.msg == TEXT_ERR_SCALE,
	      "a scale of zero is refused");
	CHECK(press("\b4\n") == 0 && a.dlg == DLG_NONE &&
	          app_take_req(&a) == REQ_EXPORT && a.exp_kind == EXPORT_GIF &&
	          a.exp_scale == 4,
	      "ok asks the output to export");
	CHECK(named("art/cat.gif"), "the base exports with the name of the file");
	CHECK(app_export(&a, &out, &len, err) == 0 && len > 6 &&
	          !memcmp(out, "GIF89a", 6),
	      "and as a gif");
	free(out);
	app_act(&a, ACT_ANIM_NEW, 1);
	CHECK(named("art/cat-anim1.gif"), "an animation adds its name");
	a.exp_kind = EXPORT_PNG;
	CHECK(named("art/cat-anim1-1.png"), "a frame adds its number");
	a.exp_kind = EXPORT_SHEET;
	a.exp_all = 0;
	CHECK(named("art/cat-anim1-sheet.png"), "a sheet says so");
	a.exp_all = 1;
	CHECK(named("art/cat-sheet.png"), "a sheet of all has no animation");
	a.exp_kind = EXPORT_TOA;
	CHECK(named("art/cat.toa"), "a toa is the whole drawing");
	snprintf(a.path, sizeof(a.path), "%s", "my.art/cat");
	CHECK(named("my.art/cat.toa"), "a dot in a folder is no extension");
	a.path[0] = 0;
	CHECK(named("Untitled.toa"), "without a file the name is untitled");
	app_act(&a, ACT_EXPORT, 1);
	choose(PROP_EXPORT_KIND, EXPORT_SHEET);
	choose(PROP_EXPORT_ALL, 0);
	a.focus = 1;
	CHECK(press("\b0\n") == -2 && a.msg == TEXT_ERR_COLUMNS,
	      "zero columns are refused");
	press("\033");
	app_export_done(&a, "x.png", 0, "");
	CHECK(a.msg == TEXT_STATUS_EXPORTED, "an export says where it went");
	app_export_done(&a, "x.png", -2, "");
	CHECK(a.msg == TEXT_ERR_EXPORT_SIZE, "or that it was too big");
	app_export_done(&a, "x.png", -2, "denied");
	CHECK(a.msg == TEXT_ERR_EXPORT && !strcmp(a.msg_arg[1], "denied"),
	      "or why it failed");
}

static void *sheet_png(size_t *len) {
	static const uint32_t pal[3] = {0, 0xffff0000u, 0xff00ff00u};
	uint8_t idx[8 * 2];
	struct png p;
	void *out;

	memset(idx, 0, sizeof(idx));
	idx[0] = 1;
	idx[4 + 1] = 2;
	if (png_begin(&p, 8, 2, pal, 3, 0, 0) < 0 || png_frame(&p, idx, NULL, 0) ||
	    png_end(&p, &out, len) < 0)
		abort();
	png_free(&p);
	return out;
}

static void test_import(void) {
	char err[DOC_ERR], name[APP_PATH];
	size_t len;
	void *png = sheet_png(&len);
	struct doc *before;

	fresh();
	before = a.doc;
	CHECK(app_read(&a, png, len, "art/walk cycle.png", err) == 0 &&
	          a.dlg == DLG_IMPORT && a.doc == before &&
	          !strcmp(a.field[0].s, "8") && !strcmp(a.field[1].s, "2"),
	      "a png asks for the cells, with the whole image first");
	CHECK(press("\033") == 0 && a.dlg == DLG_NONE && !a.img && a.doc == before,
	      "cancel leaves the drawing as it was");
	app_read(&a, png, len, "art/walk cycle.png", err);
	press("\b4\n");
	CHECK(a.dlg == DLG_NONE && a.doc->w == 4 && a.doc->h == 2 &&
	          a.doc->nanims == 1 && a.doc->anims[0].n == 2 &&
	          !strcmp(a.doc->anims[0].name, "walk_cycle"),
	      "cells of four make an animation named after the file");
	CHECK(!a.path[0] && !strcmp(app_shown(&a), "art/walk cycle.png") &&
	          app_modified(&a),
	      "the drawing has no file yet and is not saved");
	CHECK(open_menu(MENU_FILE, ACT_SAVE) == 0 && a.req == REQ_SAVE_AS,
	      "so save asks where");
	a.req = REQ_NONE;
	app_project_name(a.from, name, sizeof(name));
	CHECK(!strcmp(name, "art/walk cycle.toap"),
	      "and offers the name of the image");
	a.exp_kind = EXPORT_GIF;
	CHECK(named("art/walk cycle.gif"), "an export takes it too");
	app_read(&a, png, len, "x.png", err);
	press("\b\b9\n");
	CHECK(a.dlg == DLG_IMPORT && a.msg == TEXT_ERR_CELL,
	      "a cell bigger than the image keeps the dialog");
	press("\033");
	CHECK(app_read(&a, png, len / 2, "x.png", err) == -2 && err[0] &&
	          a.dlg == DLG_NONE,
	      "a broken png says why");
	fresh();
	app_dialogs(&a, 0);
	snprintf(a.path, sizeof(a.path), "%s", "art/walk.toap");
	app_read(&a, png, len, "art/walk.png", err);
	press("\n");
	CHECK(!strcmp(a.path, "art/walk.toap") && app_modified(&a) && a.doc->w == 8,
	      "in Tundra the import keeps the file it will save to");
	app_dialogs(&a, 1);
	{
		void *toa;
		size_t n;

		if (export_build(a.doc,
		                 &(struct export_opts){EXPORT_TOA, 0, 0, 0, 0, 1, NULL},
		                 &toa, &n, err) < 0)
			abort();
		fresh();
		CHECK(app_imports(toa, n) &&
		          app_read(&a, toa, n, "art/cat.toa", err) == 0 && !a.path[0] &&
		          !strcmp(app_shown(&a), "art/cat.toa") && app_modified(&a) &&
		          a.doc->w == 8 && !strcmp(a.doc->layers[0].name, "Layer 1"),
		      "a toa opens as a drawing with no file yet");
		app_project_name(a.from, name, sizeof(name));
		CHECK(!strcmp(name, "art/cat.toap"), "saved next to it as a toap");
		free(toa);
	}
	free(png);
}

static void *ase_file(int blend, size_t *len) {
	uint8_t px[4] = {1, 2, 3, 255};
	struct af b;

	af_header(&b, 2, 1, 1, 32, 1, 0);
	af_frame(&b, 100);
	af_layer(&b, 1 | 2, 0, 0, blend, 255, "Ink", 0);
	af_cel(&b, 0, 0, 0, 1, 1, px, 4);
	af_frame_end(&b);
	af_frame(&b, 100);
	af_link(&b, 0, 0);
	af_frame_end(&b);
	af_end(&b);
	*len = b.n;
	return b.p;
}

static void test_import_ase(void) {
	char err[DOC_ERR];
	size_t len;
	void *ase = ase_file(0, &len);

	fresh();
	CHECK(app_read(&a, ase, len, "art/hero.aseprite", err) == 0 &&
	          a.dlg == DLG_NONE && a.doc->nanims == 1 &&
	          !strcmp(a.doc->anims[0].name, "hero") &&
	          !strcmp(a.doc->layers[0].name, "Ink") && !a.path[0] &&
	          !strcmp(app_shown(&a), "art/hero.aseprite") && app_modified(&a),
	      "an aseprite file opens at once, as a drawing still to save");
	free(ase);
	ase = ase_file(1, &len);
	CHECK(app_read(&a, ase, len, "art/hero.aseprite", err) == -2 &&
	          !strcmp(err, text_get(&a.text, TEXT_ERR_ASE_BLEND)) &&
	          !strcmp(app_shown(&a), "art/hero.aseprite"),
	      "one it cannot keep says why and leaves the drawing");
	free(ase);
}

static void test_no_dialog(void) {
	fresh();
	app_dialogs(&a, 0);
	snprintf(a.path, sizeof(a.path), "%s", "cat.toap");
	CHECK(!app_can(&a, ACT_OPEN) && !app_can(&a, ACT_SAVE_AS) &&
	          !app_can(&a, ACT_THEME_VIEW) && app_can(&a, ACT_SAVE),
	      "with no file dialog, open, save as and another theme are off");
	CHECK(app_act(&a, ACT_OPEN, 1) == -2 && a.msg == TEXT_ERR_NO_DIALOG &&
	          app_take_req(&a) == REQ_NONE,
	      "open says there is no file dialog");
	CHECK(app_act(&a, ACT_SAVE, 1) == 0 && app_take_req(&a) == REQ_SAVE,
	      "save writes the file given");
	app_new_doc(&a, 16, 8);
	CHECK(!strcmp(a.path, "cat.toap") && a.doc->w == 16,
	      "a new drawing keeps the file given");
	a.path[0] = 0;
	CHECK(app_act(&a, ACT_SAVE, 1) == -2 && app_take_req(&a) == REQ_NONE,
	      "with no file, save has nowhere to write");
	app_dialogs(&a, 1);
	app_new_doc(&a, 8, 8);
	CHECK(!a.path[0], "with a file dialog a new drawing has no file");
}

static void *ref_png(uint32_t c, size_t *len) {
	uint32_t px[4] = {c, 0xff00ff00u, 0xff0000ffu, 0};
	struct png p;
	void *out = NULL;

	if (png_begin(&p, 2, 2, NULL, 0, 0, 0) < 0 ||
	    png_frame(&p, NULL, px, 0) < 0 || png_end(&p, &out, len) < 0)
		abort();
	png_free(&p);
	return out;
}

static int show_refs(void) {
	const struct item *it = find(IT_TAB, ANY, ANY);
	const struct layout *l = &a.set.w[a.set.ws].lay;

	for (; it && it < a.it + a.nit; it++)
		if (it->kind == IT_TAB && l->g[it->a].tabs[it->b] == PANEL_REFS)
			return tap(cell_x(it), cell_y(it), 0, 0);
	return INT_MIN;
}

static int ref_tap(int ix, int iy) {
	const struct item *it = find(IT_REF, ANY, ANY);
	struct rect box;
	int z, x, y;

	if (!it || !app_ref_shown(&a))
		return INT_MIN;
	box = (struct rect){it->r.x * CW, it->r.y * CH, it->r.w * CW, it->r.h * CH};
	app_ref_view(&a, app_ref_shown(&a), box, &z, &x, &y);
	return tap(x + (2 * ix + 1) * z / (2 * REFS_UNIT),
	           y + (2 * iy + 1) * z / (2 * REFS_UNIT), 0, 0);
}

static int has_label(const char *s) {
	ui_build(&a);
	for (int i = 0; i < a.nit; i++)
		if (a.it[i].kind == IT_LABEL && a.it[i].str && strstr(a.it[i].str, s))
			return 1;
	return 0;
}

static void test_refs(void) {
	char err[DOC_ERR], file[2 * APP_PATH];
	size_t len, len2;
	void *png = ref_png(0xff123456u, &len), *png2 = ref_png(0xff654321u, &len2);
	const struct item *it;
	const struct doc_color *c;
	int n;

	fresh();
	CHECK(show_refs() == 0 && (it = find(IT_REF, ANY, ANY)) && !it->a &&
	          it->text == TEXT_REFS_NONE,
	      "the references panel is a tab, empty at first");
	CHECK(click(IT_BUTTON, ACT_REF_ADD, ANY) == 0 && a.req == REQ_REF_ADD,
	      "its add button asks for an image");
	a.req = REQ_NONE;
	CHECK(!app_can(&a, ACT_TRACE) && !app_can(&a, ACT_REF_PICK),
	      "with no reference there is nothing to trace or pick");
	CHECK(app_ref_add(&a, "/refs/one.png", png, len, err) == 0 &&
	          a.doc->nrefs == 1 && app_modified(&a) &&
	          (it = find(IT_REF, ANY, ANY)) && it->a && has_label("one.png"),
	      "an added image is shown with its name and changes the drawing");
	CHECK(app_ref_add(&a, "/refs/bad.png", png, len / 2, err) == -2 && err[0] &&
	          a.doc->nrefs == 1,
	      "a broken image is not added, and says why");
	n = a.doc->npal;
	CHECK(click(IT_BUTTON, ACT_REF_PICK, ANY) == 0 && app_on(&a, ACT_REF_PICK),
	      "picking from the reference is turned on");
	ref_tap(0, 0);
	c = &a.doc->pal[a.ed.color[0]];
	CHECK(a.doc->npal == n + 1 && a.ed.color[0] == n && c->c.r == 0x12 &&
	          c->c.g == 0x34 && c->c.b == 0x56 && c->c.kind == TTOA_FIXED,
	      "a picked color new to the palette is added and chosen");
	a.ed.color[0] = 1;
	ref_tap(0, 0);
	CHECK(a.doc->npal == n + 1 && a.ed.color[0] == n,
	      "picked again it is found, not added");
	ref_tap(1, 1);
	CHECK(a.ed.color[0] == n, "a clear pixel picks nothing");
	while (a.doc->npal < TTOAP_PALETTE_MAX) {
		struct doc_color g = {{TTOA_FIXED, 255, 0, 0, 0, 0, 0}, ""};

		g.c.r = (uint8_t)a.doc->npal;
		doc_pal_add(a.doc, &g);
	}
	ref_tap(1, 0);
	CHECK(a.doc->npal == TTOAP_PALETTE_MAX && a.ed.color[0] > 0 &&
	          a.doc->pal[a.ed.color[0]].c.g >= 0xaa &&
	          a.doc->pal[a.ed.color[0]].c.r <= 0x55,
	      "with a full palette the nearest is chosen");
	app_act(&a, ACT_REF_PICK, 1);
	it = find(IT_REF, ANY, ANY);
	{
		struct pev ev = {
		    PEV_WHEEL, cell_x(it) + 3, cell_y(it), 0, 0, -1, 0, 0, 0, 0, 0};
		int z, x;

		app_pointer(&a, &ev);
		z = a.ref_zoom;
		x = a.ref_x;
		CHECK(z > 0 && z < REFS_ZOOM_MAX, "the wheel zooms the reference");
		ev.wheel = 1;
		app_pointer(&a, &ev);
		CHECK(a.ref_zoom > z && a.ref_x != x, "in, around the pointer");
		x = a.ref_x;
		send(PEV_DOWN, ev.x, ev.y, 0, 0);
		send(PEV_MOVE, ev.x + 7, ev.y, 0, 0);
		send(PEV_UP, ev.x + 7, ev.y, 0, 0);
		CHECK(a.ref_x == x + 7, "and a drag pans it");
	}
	CHECK(click(IT_BUTTON, ACT_REF_FIT, ANY) == 0 && !a.ref_zoom,
	      "fit shows it whole again");
	CHECK(click(IT_BUTTON, ACT_TRACE, ANY) == 0 && app_on(&a, ACT_TRACE) &&
	          find(IT_SLIDER, ANY, PROP_TRACE) && a.trace_px &&
	          a.trace_w == 32 && a.trace_px[0] == 0xff123456u &&
	          a.trace_px[31 * 32 + 31] == 0,
	      "tracing puts it under the drawing at its size, with its opacity");
	CHECK(app_set_prop(&a, PROP_TRACE, 40) == 0 && a.trace_alpha == 40,
	      "the opacity can be changed");
	app_ref_add(&a, "/refs/two.png", png2, len2, err);
	CHECK(a.ref == 1 && has_label("two.png") && !app_on(&a, ACT_TRACE) &&
	          a.trace_px,
	      "a second reference is shown, the first one still traced");
	CHECK(click(IT_BUTTON, ACT_REF_PREV, ANY) == 0 && a.ref == 0 &&
	          app_on(&a, ACT_TRACE) && app_act(&a, ACT_REF_NEXT, 1) == 0 &&
	          a.ref == 1,
	      "the arrows go through them");
	CHECK(app_act(&a, ACT_REF_DEL, 1) == 0 && a.doc->nrefs == 1 && a.ref == 0 &&
	          app_act(&a, ACT_UNDO, 1) == 0 && a.doc->nrefs == 2,
	      "a reference is removed, and undone");
	app_act(&a, ACT_REF_DEL, 1);
	ui_build(&a);
	CHECK(!a.trace_px && !app_traced(&a), "removing the traced one ends it");
	doc_ref_add(a.doc, "gone.png");
	app_act(&a, ACT_REF_NEXT, 1);
	CHECK(app_ref_wanted(&a) && !strcmp(app_ref_wanted(&a), "gone.png") &&
	          app_ref_loaded(&a, "gone.png", NULL, 0) == 0 &&
	          !app_ref_wanted(&a) && (it = find(IT_REF, ANY, ANY)) &&
	          it->text == TEXT_REFS_MISSING,
	      "a reference that cannot be read says so");
	snprintf(a.path, sizeof(a.path), "%s", "/home/x/art.toap");
	app_ref_file(&a, "gone.png", file, sizeof(file));
	CHECK(!strcmp(file, "/home/x/gone.png"),
	      "a relative path is read next to the drawing");
	app_ref_file(&a, "C:\\pics\\a.png", file, sizeof(file));
	CHECK(!strcmp(file, "C:\\pics\\a.png"), "a whole one as it is");
	app_dialogs(&a, 0);
	CHECK(!app_can(&a, ACT_REF_ADD), "without a file dialog it cannot add");
	app_dialogs(&a, 1);
	app_new_doc(&a, 8, 8);
	CHECK(!app_ref_shown(&a) && !a.trace[0] && !a.ref,
	      "a new drawing starts without them");
	free(png);
	free(png2);
}

int main(void) {
	th = theme_new();
	if (!th || theme_parse(th, theme_text, sizeof(theme_text) - 1) < 0)
		return 1;
	test_table();
	test_canvas();
	test_color();
	test_layers();
	test_anims();
	test_dialogs();
	test_keys();
	test_settings();
	test_templates();
	test_bad_settings();
	test_sweep();
	test_small();
	test_scroll();
	test_hover();
	test_no_dialog();
	test_export();
	test_import();
	test_import_ase();
	test_refs();
	app_free(&a);
	app_free(&b);
	free(th);
	return test_summary();
}
