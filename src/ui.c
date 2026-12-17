#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "app.h"
#include "decode.h"
#include "export.h"

#define SEP LAYOUT_SEP
#define UI_TALL 4096
#define UI_ICON_W 4

static const int ui_menu_texts[MENU_COUNT] = {
    TEXT_MENU_FILE,  TEXT_MENU_EDIT, TEXT_MENU_VIEW,
    TEXT_MENU_LAYER, TEXT_MENU_ANIM, TEXT_MENU_HELP,
};

static const int ui_menu_file[] = {ACT_NEW,    ACT_OPEN, ACT_SAVE, ACT_SAVE_AS,
                                   ACT_EXPORT, SEP,      ACT_QUIT, -1};
static const int ui_menu_edit[] = {
    ACT_UNDO,  ACT_REDO,     SEP,        ACT_CUT,        ACT_COPY,
    ACT_PASTE, ACT_CLEAR,    SEP,        ACT_SELECT_ALL, ACT_SELECT_NONE,
    SEP,       ACT_FLIP_H,   ACT_FLIP_V, ACT_ROTATE_CW,  ACT_ROTATE_CCW,
    SEP,       ACT_SETTINGS, -1};
static const int ui_menu_view[] = {ACT_ZOOM_IN,
                                   ACT_ZOOM_OUT,
                                   ACT_ZOOM_FIT,
                                   ACT_ZOOM_ONE,
                                   SEP,
                                   ACT_GRID,
                                   ACT_TILE_MODE,
                                   SEP,
                                   ACT_UNDER_CHECKER,
                                   ACT_UNDER_TUNDRA,
                                   ACT_UNDER_COLOR,
                                   SEP,
                                   ACT_THEME_VIEW,
                                   ACT_THEME_BACK,
                                   -1};
static const int ui_menu_layer[] = {
    ACT_LAYER_NEW,  ACT_LAYER_DUP,  ACT_LAYER_DEL,    SEP,
    ACT_LAYER_UP,   ACT_LAYER_DOWN, ACT_LAYER_MERGE,  SEP,
    ACT_LAYER_HIDE, ACT_LAYER_LOCK, ACT_LAYER_RENAME, -1};
static const int ui_menu_anim[] = {ACT_ANIM_NEW,
                                   ACT_ANIM_DUP,
                                   ACT_ANIM_DEL,
                                   ACT_ANIM_UP,
                                   ACT_ANIM_DOWN,
                                   ACT_ANIM_RENAME,
                                   ACT_ANIM_LOOP,
                                   SEP,
                                   ACT_FRAME_NEW,
                                   ACT_FRAME_DUP,
                                   ACT_FRAME_DEL,
                                   ACT_FRAME_LEFT,
                                   ACT_FRAME_RIGHT,
                                   ACT_FRAME_TIME,
                                   SEP,
                                   ACT_FRAME_PREV,
                                   ACT_FRAME_NEXT,
                                   ACT_PLAY,
                                   SEP,
                                   ACT_FRAME_COLORS,
                                   ACT_CYCLE,
                                   -1};
static const int ui_menu_help[] = {ACT_KEYS, ACT_ABOUT, -1};

static const int *const ui_menus[MENU_COUNT] = {
    ui_menu_file,  ui_menu_edit, ui_menu_view,
    ui_menu_layer, ui_menu_anim, ui_menu_help,
};

static const int ui_group_texts[TG_COUNT] = {
    TEXT_GROUP_PEN,  TEXT_GROUP_ERASER, TEXT_GROUP_SHAPE,
    TEXT_GROUP_FILL, TEXT_GROUP_PICK,   TEXT_GROUP_SELECT,
};

static const int ui_panel_texts[PANEL_COUNT] = {
    TEXT_PANEL_TOOLS,  TEXT_PANEL_VARIANTS, TEXT_PANEL_PROPS,
    TEXT_PANEL_COLOR,  TEXT_PANEL_PALETTE,  TEXT_PANEL_PREVIEW,
    TEXT_PANEL_LAYERS, TEXT_PANEL_ANIMS,    TEXT_PANEL_TIMELINE,
    TEXT_PANEL_REFS,
};

static const int ui_layer_acts[] = {ACT_LAYER_NEW,
                                    ACT_LAYER_DUP,
                                    ACT_LAYER_DEL,
                                    ACT_LAYER_UP,
                                    ACT_LAYER_DOWN,
                                    ACT_LAYER_MERGE,
                                    -1};
static const int ui_anim_acts[] = {
    ACT_ANIM_NEW,    ACT_ANIM_DUP,  ACT_ANIM_DEL, ACT_ANIM_UP, ACT_ANIM_DOWN,
    ACT_ANIM_RENAME, ACT_ANIM_LOOP, ACT_CYCLE,    -1};
static const int ui_frame_acts[] = {ACT_FRAME_PREV,
                                    ACT_PLAY,
                                    ACT_FRAME_NEXT,
                                    ACT_FRAME_NEW,
                                    ACT_FRAME_DUP,
                                    ACT_FRAME_DEL,
                                    ACT_FRAME_LEFT,
                                    ACT_FRAME_RIGHT,
                                    ACT_FRAME_TIME,
                                    ACT_FRAME_COLORS,
                                    -1};
static const int ui_ramp_acts[] = {ACT_COLOR_ADD, ACT_RAMP_NEW, ACT_RAMP_DEL,
                                   ACT_RAMP_RENAME, -1};
static const int ui_keyboard_acts[] = {
    ACT_LEFT,  ACT_DOWN,  ACT_UP,     ACT_RIGHT, ACT_PEN_DOWN,    ACT_PEN_UP,
    ACT_PAINT, ACT_ERASE, ACT_VISUAL, ACT_PUT,   ACT_LAYOUT_DONE, -1};

static struct item ui_spare;

static int ui_in(struct rect r, int x, int y) {
	return x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h;
}

static int ui_cells(const char *s) {
	int n = 0;

	for (; *s; s++)
		n += ((unsigned char)*s & 0xc0) != 0x80;
	return n;
}

static struct item *ui_add(struct app *a, int kind, struct rect r) {
	struct item *it;

	if (a->nit == a->capit) {
		int cap = a->capit ? a->capit * 2 : 512;
		struct item *n = realloc(a->it, (size_t)cap * sizeof(*n));

		if (!n) {
			memset(&ui_spare, 0, sizeof(ui_spare));
			return &ui_spare;
		}
		a->it = n;
		a->capit = cap;
	}
	it = &a->it[a->nit++];
	memset(it, 0, sizeof(*it));
	it->kind = kind;
	it->r = r;
	it->act = -1;
	it->text = -1;
	return it;
}

static const char *ui_str(struct app *a, const char *s) {
	size_t n = strlen(s) + 1;
	char *p;

	if (a->npool + n > sizeof(a->pool))
		return "";
	p = a->pool + a->npool;
	memcpy(p, s, n);
	a->npool += n;
	return p;
}

static const char *ui_fill(struct app *a, int text, const char *a1,
                           const char *a2) {
	char buf[256];
	const char *args[] = {a1, a2};

	text_fill(buf, sizeof(buf), text_get(&a->text, text), args, 2);
	return ui_str(a, buf);
}

static const char *ui_int(struct app *a, int v) {
	char buf[16];

	snprintf(buf, sizeof(buf), "%d", v);
	return ui_str(a, buf);
}

static const char *ui_tx(const struct app *a, int text) {
	return text_get(&a->text, text);
}

static void ui_area(struct app *a, struct rect r, int area) {
	ui_add(a, IT_AREA, r)->a = area;
}

static struct item *ui_label(struct app *a, struct rect r, int text,
                             const char *str) {
	struct item *it = ui_add(a, IT_LABEL, r);

	it->text = text;
	it->str = str;
	return it;
}

static const char *ui_keys_of(struct app *a, int act) {
	struct binding b;
	char buf[96];

	if (keys_of(&a->set.keys, act, &b, 1) < 1)
		return "";
	keys_show(&a->text, &b, buf, sizeof(buf));
	return ui_str(a, buf);
}

static struct item *ui_button(struct app *a, struct rect r, int act,
                              int style) {
	struct item *it = ui_add(a, IT_BUTTON, r);

	it->act = act;
	it->text = act_texts[act];
	it->flags = (style == BUTTONS_LABELS ? IT_NAME
	             : style == BUTTONS_BOTH ? IT_ICON | IT_NAME
	                                     : IT_ICON) |
	            (app_can(a, act) ? 0 : IT_OFF) | (app_on(a, act) ? IT_ON : 0);
	return it;
}

static int ui_button_w(const struct app *a, int act, int style) {
	int n = ui_cells(ui_tx(a, act_texts[act]));

	return style == BUTTONS_ICONS    ? UI_ICON_W
	       : style == BUTTONS_LABELS ? n + 2
	                                 : n + 6;
}

static void ui_buttons(struct app *a, struct rect b, int y, const int *acts) {
	int x = b.x;

	for (int i = 0; acts[i] >= 0 && x + UI_ICON_W <= b.x + b.w;
	     i++, x += UI_ICON_W)
		ui_button(a, (struct rect){x, y, UI_ICON_W, 1}, acts[i], BUTTONS_ICONS);
}

static int ui_menu_x(const struct app *a, int menu) {
	int x = 1;

	for (int i = 0; i < menu; i++)
		x += ui_cells(ui_tx(a, ui_menu_texts[i])) + 2;
	return x;
}

static void ui_menubar(struct app *a) {
	struct rect m = a->place.menu;

	ui_area(a, m, AREA_MENU);
	for (int i = 0; i < MENU_COUNT; i++) {
		int w = ui_cells(ui_tx(a, ui_menu_texts[i])) + 2;
		struct item *it =
		    ui_add(a, IT_MENU, (struct rect){ui_menu_x(a, i), m.y, w, 1});

		it->a = i;
		it->text = ui_menu_texts[i];
		it->flags = (a->menu == i ? IT_ON : 0) | (a->edit ? IT_OFF : 0);
	}
}

static void ui_dropdown(struct app *a) {
	const int *acts = ui_menus[a->menu];
	int w = 8, h = 0, x = ui_menu_x(a, a->menu), y = 1;

	for (int i = 0; acts[i] >= 0; i++, h++) {
		int n;

		if (acts[i] == SEP)
			continue;
		n = ui_cells(ui_tx(a, act_texts[acts[i]])) + 4 +
		    ui_cells(ui_keys_of(a, acts[i])) + 2;
		w = n > w ? n : w;
	}
	if (a->menu == MENU_VIEW) {
		h += 2 + a->set.nws;
		for (int i = 0; i < a->set.nws; i++)
			if (ui_cells(a->set.w[i].name) + 4 > w)
				w = ui_cells(a->set.w[i].name) + 4;
	}
	if (x + w > a->cols)
		x = a->cols - w < 0 ? 0 : a->cols - w;
	a->imenu = a->nit;
	ui_area(a, (struct rect){x, y, w, h}, AREA_POPUP);
	for (int i = 0; acts[i] >= 0; i++, y++) {
		struct item *it;

		if (acts[i] == SEP) {
			ui_add(a, IT_SEP, (struct rect){x, y, w, 1});
			continue;
		}
		it = ui_add(a, IT_ENTRY, (struct rect){x, y, w, 1});
		it->act = acts[i];
		it->text = act_texts[acts[i]];
		it->str = ui_keys_of(a, acts[i]);
		it->flags = (app_can(a, acts[i]) ? 0 : IT_OFF) |
		            (app_on(a, acts[i]) ? IT_ON : 0);
	}
	if (a->menu != MENU_VIEW)
		return;
	ui_add(a, IT_SEP, (struct rect){x, y++, w, 1});
	ui_label(a, (struct rect){x, y++, w, 1}, TEXT_MENU_WORKSPACES, NULL);
	for (int i = 0; i < a->set.nws; i++, y++) {
		struct item *it = ui_add(a, IT_WS, (struct rect){x, y, w, 1});

		it->a = i;
		it->str = a->set.w[i].name;
		it->flags = i == a->set.ws ? IT_ON : 0;
	}
}

static void ui_bar(struct app *a) {
	const struct layout *l = &a->set.w[a->set.ws].lay;
	struct rect b = a->place.bar;
	int x = b.x + 1;

	ui_area(a, b, AREA_BAR);
	for (int i = 0; i < l->nbar; i++) {
		int w;

		if (l->bar[i] == SEP) {
			if (x + 2 > b.x + b.w)
				break;
			ui_add(a, IT_SEP, (struct rect){x, b.y, 1, 1})->b = i;
			x += 2;
			continue;
		}
		w = ui_button_w(a, l->bar[i], a->set.buttons);
		if (x + w > b.x + b.w)
			break;
		ui_button(a, (struct rect){x, b.y, w, 1}, l->bar[i], a->set.buttons)
		    ->b = i;
		x += w;
	}
}

static void ui_popup(struct app *a) {
	const struct layout *l = &a->set.w[a->set.ws].lay;
	int rows = a->rows - 4 < 1 ? 1 : a->rows - 4, w = 0, n = 0;
	int x = 1, y = 2;

	for (int act = 0; act < ACT_COUNT; act++) {
		int k = ui_cells(ui_tx(a, act_texts[act])) + 4;

		w = k > w ? k : w;
	}
	for (int act = 0; act < ACT_COUNT; act++) {
		int key = 0;

		for (int i = 0; ui_keyboard_acts[i] >= 0; i++)
			key |= ui_keyboard_acts[i] == act;
		n += !key;
	}
	n++;
	a->imenu = a->nit;
	ui_area(
	    a,
	    (struct rect){x, y, w * ((n + rows - 1) / rows), n < rows ? n : rows},
	    AREA_POPUP);
	n = 1;
	{
		struct item *it = ui_add(a, IT_ENTRY, (struct rect){x, y, w, 1});

		it->act = SEP;
		it->text = TEXT_WS_SEPARATOR;
	}
	for (int act = 0; act < ACT_COUNT; act++) {
		int key = 0, on = 0;
		struct item *it;

		for (int i = 0; ui_keyboard_acts[i] >= 0; i++)
			key |= ui_keyboard_acts[i] == act;
		if (key)
			continue;
		for (int i = 0; i < l->nbar; i++)
			on |= l->bar[i] == act;
		it = ui_add(a, IT_ENTRY,
		            (struct rect){x + n / rows * w, y + n % rows, w, 1});
		it->act = act;
		it->text = act_texts[act];
		it->flags = on ? IT_ON : 0;
		n++;
	}
}

static int ui_row(struct rect b, int y) { return y < b.y + b.h; }

static void ui_slider(struct app *a, struct rect b, int *y, int text,
                      int prop) {
	int lw = b.w / 3 < 10 ? b.w / 3 : 10, lo, hi;
	struct item *it;

	if (!ui_row(b, *y))
		return;
	ui_label(a, (struct rect){b.x, *y, lw, 1}, text, NULL);
	it = ui_add(a, IT_SLIDER, (struct rect){b.x + lw, *y, b.w - lw, 1});
	app_prop_range(a, prop, &lo, &hi);
	it->a = prop;
	it->b = app_prop(a, prop);
	it->str = ui_int(a, it->b);
	(*y)++;
}

static void ui_choices(struct app *a, struct rect b, int *y, int prop,
                       const int *values, const int *texts, int n) {
	int x = b.x;

	if (!ui_row(b, *y))
		return;
	for (int i = 0; i < n; i++) {
		int w = i == n - 1 ? b.x + b.w - x : b.w / n;
		struct item *it = ui_add(a, IT_CHOICE, (struct rect){x, *y, w, 1});

		it->a = prop;
		it->b = values[i];
		it->text = texts[i];
		it->flags = app_prop(a, prop) == values[i] ? IT_ON : 0;
		x += w;
	}
	(*y)++;
}

static void ui_check(struct app *a, struct rect b, int *y, int act) {
	struct item *it;

	if (!ui_row(b, *y))
		return;
	it = ui_add(a, IT_CHECK, (struct rect){b.x, *y, b.w, 1});
	it->act = act;
	it->text = act_texts[act];
	it->flags = (app_on(a, act) ? IT_ON : 0) | (app_can(a, act) ? 0 : IT_OFF);
	(*y)++;
}

static void ui_pcheck(struct app *a, struct rect b, int *y, int prop,
                      int text) {
	struct item *it;

	if (!ui_row(b, *y))
		return;
	it = ui_add(a, IT_CHECK, (struct rect){b.x, *y, b.w, 1});
	it->a = prop;
	it->text = text;
	it->flags = app_prop(a, prop) ? IT_ON : 0;
	(*y)++;
}

static void ui_tools(struct app *a, struct rect b) {
	int x = b.x, y = b.y, g = app_tool_group((int)a->ed.tool);

	for (int i = 0; i < TG_COUNT; i++, x += UI_ICON_W) {
		struct item *it;

		if (x + UI_ICON_W > b.x + b.w) {
			x = b.x;
			y++;
		}
		if (!ui_row(b, y))
			return;
		it = ui_add(a, IT_TOOL, (struct rect){x, y, UI_ICON_W, 1});
		it->a = i;
		it->text = ui_group_texts[i];
		it->flags = IT_ICON | (i == g ? IT_ON : 0);
	}
}

static void ui_variants(struct app *a, struct rect b) {
	int g = app_tool_group((int)a->ed.tool), y = b.y;

	for (int t = 0; t <= TOOL_SHADE && ui_row(b, y); t++) {
		struct item *it;

		if (app_tool_group(t) != g)
			continue;
		it = ui_add(a, IT_VARIANT, (struct rect){b.x, y++, b.w, 1});
		it->a = t;
		it->act = app_tool_act(t);
		it->text = act_texts[it->act];
		it->flags = IT_ICON | IT_NAME | (t == (int)a->ed.tool ? IT_ON : 0);
	}
}

static void ui_props(struct app *a, struct rect b) {
	static const int brushes[] = {BRUSH_SQUARE, BRUSH_ROUND, BRUSH_FLAT};
	static const int brush_texts[] = {TEXT_PROP_SQUARE, TEXT_PROP_ROUND,
	                                  TEXT_PROP_FLAT};
	static const int patterns[] = {2, 4};
	static const int pattern_texts[] = {TEXT_PROP_P2, TEXT_PROP_P4};
	int t = (int)a->ed.tool, y = b.y;
	int paints = t != TOOL_FILL && t != TOOL_PICK && t != TOOL_REPLACE &&
	             t != TOOL_SELECT && t != TOOL_WAND;
	int freehand = t == TOOL_PENCIL || t == TOOL_ERASER || t == TOOL_DITHER ||
	               t == TOOL_SHADE;

	if (paints) {
		ui_slider(a, b, &y, TEXT_PROP_SIZE, PROP_SIZE);
		ui_choices(a, b, &y, PROP_BRUSH, brushes, brush_texts, 3);
		if (a->ed.brush == BRUSH_FLAT)
			ui_slider(a, b, &y, TEXT_PROP_ANGLE, PROP_ANGLE);
	}
	if (t == TOOL_DITHER) {
		ui_choices(a, b, &y, PROP_PATTERN, patterns, pattern_texts, 2);
		ui_slider(a, b, &y, TEXT_PROP_DENSITY, PROP_DENSITY);
	}
	if (t == TOOL_SHADE) {
		if (ui_row(b, y))
			ui_label(a, (struct rect){b.x, y++, b.w, 1}, TEXT_PROP_RAMP, NULL);
		for (int r = 0; r < a->doc->nramps && ui_row(b, y); r++) {
			struct item *it =
			    ui_add(a, IT_RAMP, (struct rect){b.x, y++, b.w, 1});

			it->a = r;
			it->str = a->doc->ramps[r].name;
			it->flags = r == a->ed.ramp ? IT_ON : 0;
		}
	}
	if (freehand)
		ui_check(a, b, &y, ACT_PIXEL_PERFECT);
	if (t == TOOL_RECT || t == TOOL_ELLIPSE)
		ui_check(a, b, &y, ACT_FILLED);
	if (paints) {
		ui_check(a, b, &y, ACT_SYM_X);
		ui_check(a, b, &y, ACT_SYM_Y);
	}
	if (t != TOOL_SELECT && t != TOOL_WAND && t != TOOL_PICK)
		ui_check(a, b, &y, ACT_TILE_MODE);
}

static void ui_color(struct app *a, struct rect b) {
	const struct theme *t = a->theme;
	struct doc_color pal[TTOAP_PALETTE_MAX];
	int y = b.y, idx[THEME_MAX], n, x;
	const struct doc_color *c;

	doc_frame_palette(a->doc, a->frame_colors ? a->ed.frame : 0, pal);
	for (int s = 0; s < 2 && ui_row(b, y); s++) {
		struct item *it =
		    ui_add(a, IT_SWATCH, (struct rect){b.x + s * 5, y, 4, 1});

		it->a = a->ed.color[s];
		it->b = s;
		it->argb = theme_resolve(a->other ? a->other : t, &pal[it->a]);
	}
	if (ui_row(b, y))
		ui_button(a, (struct rect){b.x + 10, y++, UI_ICON_W, 1},
		          ACT_SWAP_COLORS, BUTTONS_ICONS);
	ui_slider(a, b, &y, TEXT_COLOR_RED, PROP_RED);
	ui_slider(a, b, &y, TEXT_COLOR_GREEN, PROP_GREEN);
	ui_slider(a, b, &y, TEXT_COLOR_BLUE, PROP_BLUE);
	ui_slider(a, b, &y, TEXT_COLOR_ALPHA, PROP_ALPHA);
	c = &pal[a->ed.color[0]];
	if (c->c.kind != TTOA_FIXED && ui_row(b, y)) {
		char name[16];

		if (c->c.kind == TTOA_TERMINAL)
			snprintf(name, sizeof(name), "color%u", (unsigned)c->c.ref);
		ui_label(a, (struct rect){b.x, y++, b.w, 1}, -1,
		         ui_fill(a, TEXT_COLOR_OF_THEME,
		                 c->c.kind == TTOA_TERMINAL ? name : c->name, NULL));
	}
	ui_check(a, b, &y, ACT_FRAME_COLORS);
	if (!t || !ui_row(b, y))
		return;
	ui_label(a, (struct rect){b.x, y++, b.w, 1}, TEXT_COLOR_THEME, NULL);
	n = theme_picks(t, idx, THEME_MAX);
	x = b.x;
	for (int i = 0; i < n; i++, x += 2) {
		struct item *it;

		if (x + 2 > b.x + b.w) {
			x = b.x;
			y++;
		}
		if (!ui_row(b, y))
			return;
		it = ui_add(a, IT_THEME, (struct rect){x, y, 2, 1});
		it->a = idx[i];
		it->str = t->c[idx[i]].name;
		it->argb = t->c[idx[i]].argb;
	}
}

static void ui_palette(struct app *a, struct rect b) {
	const struct theme *t = a->other ? a->other : a->theme;
	struct doc_color pal[TTOAP_PALETTE_MAX];
	int x = b.x, y = b.y;

	doc_frame_palette(a->doc, a->frame_colors ? a->ed.frame : 0, pal);
	for (int i = 0; i < a->doc->npal; i++, x += 2) {
		struct item *it;

		if (x + 2 > b.x + b.w) {
			x = b.x;
			y++;
		}
		if (!ui_row(b, y))
			return;
		it = ui_add(a, IT_SWATCH, (struct rect){x, y, 2, 1});
		it->a = i;
		it->b = -1;
		it->argb = theme_resolve(t, &pal[i]);
		it->flags = i >= a->lo && i <= a->hi && a->hi > a->lo ? IT_ON : 0;
	}
	y++;
	if (!ui_row(b, y))
		return;
	ui_buttons(a, b, y++, ui_ramp_acts);
	if (ui_row(b, y))
		ui_label(a, (struct rect){b.x, y++, b.w, 1}, TEXT_PALETTE_RAMPS, NULL);
	for (int r = 0; r < a->doc->nramps && ui_row(b, y); r++) {
		struct item *it = ui_add(a, IT_RAMP, (struct rect){b.x, y++, b.w, 1});

		it->a = r;
		it->str = a->doc->ramps[r].name;
		it->flags = r == a->ed.ramp ? IT_ON : 0;
	}
}

static int ui_window(int cur, int n, int rows) {
	if (rows < 1 || n <= rows || cur < rows)
		return 0;
	return cur - rows + 1;
}

static void ui_layers(struct app *a, struct rect b) {
	const struct doc *d = a->doc;
	int y = b.y;

	for (int l = ui_window(a->ed.layer, d->nlayers, b.h - 1);
	     l < d->nlayers && y < b.y + b.h - 1; l++, y++) {
		struct item *it =
		    ui_add(a, IT_EYE, (struct rect){b.x, y, UI_ICON_W, 1});

		it->a = l;
		it->flags = IT_ICON | (d->layers[l].flags & DOC_HIDDEN ? 0 : IT_ON);
		it =
		    ui_add(a, IT_LOCK, (struct rect){b.x + UI_ICON_W, y, UI_ICON_W, 1});
		it->a = l;
		it->flags = IT_ICON | (d->layers[l].flags & DOC_LOCKED ? IT_ON : 0);
		it = ui_add(
		    a, IT_LAYER,
		    (struct rect){b.x + 2 * UI_ICON_W, y, b.w - 2 * UI_ICON_W, 1});
		it->a = l;
		it->str = d->layers[l].name;
		it->flags = l == a->ed.layer ? IT_ON : 0;
	}
	if (b.h > 1)
		ui_buttons(a, b, b.y + b.h - 1, ui_layer_acts);
}

static void ui_anims(struct app *a, struct rect b) {
	const struct doc *d = a->doc;
	int y = b.y, cur = app_anim(a);
	struct item *it;

	if (b.h > 1) {
		it = ui_add(a, IT_ANIM, (struct rect){b.x, y++, b.w, 1});
		it->a = -1;
		it->text = TEXT_ANIMS_BASE;
		it->flags = a->ed.frame == 0 ? IT_ON : 0;
	}
	for (int i = ui_window(cur, d->nanims, b.h - 2);
	     i < d->nanims && y < b.y + b.h - 1; i++, y++) {
		it = ui_add(a, IT_ANIM, (struct rect){b.x, y, b.w, 1});
		it->a = i;
		it->str = d->anims[i].name;
		it->text = TEXT_ANIMS_FRAMES;
		it->b = d->anims[i].n;
		it->flags = (i == cur ? IT_ON : 0) | (d->anims[i].loop ? IT_ICON : 0);
	}
	if (b.h > 1)
		ui_buttons(a, b, b.y + b.h - 1, ui_anim_acts);
}

static void ui_timeline(struct app *a, struct rect b) {
	const struct doc *d = a->doc;
	int ai = app_anim(a), x = b.x - a->scroll, y = b.y + 1;
	int h = b.h - 1 < 2 ? b.h - 1 : 2, first = ai < 0 ? 0 : d->anims[ai].first;
	int n = ai < 0 ? 1 : d->anims[ai].n, k = a->ed.frame - first;

	if (b.h < 1)
		return;
	if (a->ed.frame != a->seen) {
		a->seen = a->ed.frame;
		if (k * 6 < a->scroll || (k + 1) * 6 > a->scroll + b.w)
			a->scroll = k * 6 - b.w / 12 * 6;
	}
	if (a->scroll > (n - 1) * 6)
		a->scroll = (n - 1) * 6;
	if (a->scroll < 0)
		a->scroll = 0;
	x = b.x - a->scroll;
	ui_buttons(a, b, b.y, ui_frame_acts);
	if (h < 1)
		return;
	for (k = 0; k < n; k++, x += 6) {
		struct item *it;

		if (x < b.x)
			continue;
		if (x + 6 > b.x + b.w)
			break;
		it = ui_add(a, IT_FRAME, (struct rect){x, y, 6, h});
		it->a = first + k;
		it->b = d->frames[first + k].duration;
		it->text = ai < 0 ? TEXT_ANIMS_BASE : TEXT_ANIMS_MS;
		it->str = ui_int(a, k + 1);
		it->flags = first + k == a->ed.frame ? IT_ON : 0;
	}
}

static struct rect ui_px(const struct app *a, struct rect r) {
	return (struct rect){r.x * a->cw, r.y * a->ch, r.w * a->cw, r.h * a->ch};
}

static const int ui_ref_acts[] = {ACT_REF_ADD,  ACT_REF_DEL, ACT_REF_PREV,
                                  ACT_REF_NEXT, ACT_REF_FIT, ACT_REF_PICK,
                                  ACT_TRACE,    -1};

static void ui_refs(struct app *a, struct rect b) {
	const struct doc *d = a->doc;
	const char *path = app_ref_path(a);
	const struct ref *r = app_ref_shown(a);
	int y = b.y, last = b.y + b.h - 1;
	struct item *it;

	if (b.h > 2 && path) {
		char n[32];

		snprintf(n, sizeof(n), "%d/%d", a->ref + 1, d->nrefs);
		ui_label(a, (struct rect){b.x + 1, y++, b.w - 2, 1}, -1,
		         ui_fill(a, TEXT_REFS_TITLE, n, app_base(path)));
	}
	if (b.h > 5 && app_on(a, ACT_TRACE)) {
		last--;
		ui_slider(a, (struct rect){b.x, last, b.w, 1}, &(int){last},
		          TEXT_REFS_OPACITY, PROP_TRACE);
	}
	it = ui_add(a, IT_REF, (struct rect){b.x, y, b.w, last - y});
	it->a = r && !r->bad;
	it->text = !path ? TEXT_REFS_NONE : r && r->bad ? TEXT_REFS_MISSING : -1;
	it->str = path ? app_base(path) : NULL;
	if (b.h > 1)
		ui_buttons(a, b, b.y + b.h - 1, ui_ref_acts);
}

static void ui_panel(struct app *a, int panel, struct rect b) {
	struct item *it;

	if (b.w < 1 || b.h < 1)
		return;
	switch (panel) {
	case PANEL_TOOLS:
		ui_tools(a, b);
		break;
	case PANEL_VARIANTS:
		ui_variants(a, b);
		break;
	case PANEL_PROPS:
		ui_props(a, b);
		break;
	case PANEL_COLOR:
		ui_color(a, b);
		break;
	case PANEL_PALETTE:
		ui_palette(a, b);
		break;
	case PANEL_PREVIEW:
		it = ui_add(a, IT_PREVIEW, b);
		it->a = app_preview_frame(a);
		it->flags = a->playing ? IT_ON : 0;
		break;
	case PANEL_LAYERS:
		ui_layers(a, b);
		break;
	case PANEL_ANIMS:
		ui_anims(a, b);
		break;
	case PANEL_TIMELINE:
		ui_timeline(a, b);
		break;
	case PANEL_REFS:
		ui_refs(a, b);
		break;
	}
}

static void ui_hot(struct app *a) {
	int i = a->nit - 1, x, y;

	if (!a->hover || a->drag != DRAG_NONE || a->cw < 1 || a->ch < 1)
		return;
	x = a->hx / a->cw;
	y = a->hy / a->ch;
	while (i >= 0 && !ui_in(a->it[i].r, x, y))
		i--;
	if (i < 0 || (a->dlg != DLG_NONE && i <= a->idlg))
		return;
	switch (a->it[i].kind) {
	case IT_MENU:
	case IT_TAB:
	case IT_PAGE:
	case IT_LAYER:
	case IT_RAMP:
	case IT_WSROW:
	case IT_ENTRY:
	case IT_WS:
	case IT_BUTTON:
	case IT_TOOL:
	case IT_VARIANT:
	case IT_CHOICE:
	case IT_CHECK:
	case IT_EYE:
	case IT_LOCK:
	case IT_ANIM:
	case IT_FRAME:
	case IT_KEYROW:
	case IT_CMD:
	case IT_CANVAS:
	case IT_TEMPLATE:
		a->it[i].flags |= IT_HOT;
		break;
	}
}

static void ui_scroll(struct app *a, int panel, struct rect b, int first) {
	int bottom = b.y + b.h, k = first, *s = &a->pscroll[panel];

	for (int i = first; i < a->nit; i++)
		if (a->it[i].r.y + a->it[i].r.h > bottom)
			bottom = a->it[i].r.y + a->it[i].r.h;
	a->pover[panel] = bottom - (b.y + b.h);
	*s = *s > a->pover[panel] ? a->pover[panel] : *s < 0 ? 0 : *s;
	if (!a->pover[panel])
		return;
	for (int i = first; i < a->nit; i++) {
		struct item it = a->it[i];

		it.r.y -= *s;
		if (it.r.y >= b.y && it.r.y + it.r.h <= b.y + b.h)
			a->it[k++] = it;
	}
	a->nit = k;
}

static void ui_group(struct app *a, int g) {
	const struct group *gr = &a->set.w[a->set.ws].lay.g[g];
	struct rect r = a->place.group[g], b = layout_body(&a->place, g), v = b;
	int x = r.x + 1, first, p = gr->tabs[gr->active];

	if (r.w < 3 || r.h < 1)
		return;
	ui_area(a, r, AREA_PANEL);
	for (int t = 0; t < gr->ntabs && x < r.x + r.w - 1; t++) {
		int w = ui_cells(ui_tx(a, ui_panel_texts[gr->tabs[t]])) + 2;
		struct item *it;

		if (x + w > r.x + r.w - 1)
			w = r.x + r.w - 1 - x;
		it = ui_add(a, IT_TAB, (struct rect){x, r.y, w, 1});
		it->a = g;
		it->b = t;
		it->text = ui_panel_texts[gr->tabs[t]];
		it->flags = t == gr->active ? IT_ON : 0;
		x += w;
	}
	if (p <= PANEL_PALETTE)
		v.h = UI_TALL;
	first = a->nit;
	ui_panel(a, p, v);
	ui_scroll(a, p, b, first);
}

static void ui_edges(struct app *a) {
	const struct layout *l = &a->set.w[a->set.ws].lay;
	const struct place *p = &a->place;
	struct rect c = p->canvas;
	struct item *it;

	if (p->dock[DOCK_LEFT].w)
		ui_add(a, IT_EDGE, (struct rect){c.x, c.y, 1, c.h})->a = EDGE_LEFT;
	if (p->dock[DOCK_RIGHT].w)
		ui_add(a, IT_EDGE, (struct rect){c.x + c.w - 1, c.y, 1, c.h})->a =
		    EDGE_RIGHT;
	if (p->dock[DOCK_BOTTOM].h)
		ui_add(a, IT_EDGE, (struct rect){c.x, c.y + c.h - 1, c.w, 1})->a =
		    EDGE_BOTTOM;
	for (int g = 0; g < l->ngroups; g++) {
		struct rect r = p->group[g];
		int last = 1;

		if (r.w < 1 || r.h < 1)
			continue;
		if (l->g[g].dock == DOCK_FLOAT) {
			it = ui_add(a, IT_EDGE,
			            (struct rect){r.x + r.w - 1, r.y + r.h - 1, 1, 1});
			it->a = EDGE_CORNER + g;
			continue;
		}
		for (int k = g + 1; k < l->ngroups; k++)
			last &= l->g[k].dock != l->g[g].dock;
		if (last)
			continue;
		it = ui_add(a, IT_EDGE,
		            l->g[g].dock == DOCK_BOTTOM
		                ? (struct rect){r.x + r.w - 1, r.y + 1, 1, r.h - 1}
		                : (struct rect){r.x, r.y + r.h - 1, r.w, 1});
		it->a = EDGE_GROUP + g;
	}
	if (a->drag == DRAG_TAB && a->drop.kind != DROP_NONE) {
		struct rect r = c;

		if (a->drop.kind == DROP_TAB)
			r = p->group[a->drop.group];
		else if (a->drop.kind == DROP_FLOAT)
			r = (struct rect){a->drop.x, a->drop.y, LAYOUT_FLOAT_W,
			                  LAYOUT_FLOAT_H};
		else
			r = p->dock[a->drop.dock].w ? p->dock[a->drop.dock] : c;
		ui_add(a, IT_DROP, r);
	}
}

static int ui_right(struct app *a, int x, const char *str) {
	int w = ui_cells(str);
	struct rect s = a->place.status;

	if (x - w < s.x + 1)
		return x;
	ui_label(a, (struct rect){x - w, s.y, w, 1}, -1, str);
	return x - w - 3;
}

static void ui_status(struct app *a) {
	struct rect s = a->place.status;
	const struct doc *d = a->doc;
	int ai = app_anim(a), x = s.x + s.w - 1;
	char n1[16], n2[16];
	const char *left = NULL;

	if (a->edit) {
		const char *msg =
		    ui_fill(a, TEXT_WS_EDITING, a->set.w[a->set.ws].name, NULL);
		int bw = ui_button_w(a, ACT_LAYOUT_DONE, BUTTONS_LABELS);

		ui_area(a, s, AREA_BANNER);
		ui_label(a, (struct rect){s.x + 1, s.y, s.w - bw - 2, 1}, -1, msg);
		ui_button(a, (struct rect){s.x + s.w - bw - 1, s.y, bw, 1},
		          ACT_LAYOUT_DONE, BUTTONS_LABELS);
		return;
	}
	ui_area(a, s, AREA_STATUS);
	snprintf(n1, sizeof(n1), "%d", a->zoom);
	x = ui_right(a, x, ui_fill(a, TEXT_STATUS_ZOOM, n1, NULL));
	snprintf(n1, sizeof(n1), "%d", doc_tiles(d));
	x = ui_right(a, x, ui_fill(a, TEXT_STATUS_TILES, n1, NULL));
	if (ai >= 0) {
		snprintf(n1, sizeof(n1), "%d", a->ed.frame - d->anims[ai].first + 1);
		snprintf(n2, sizeof(n2), "%d", d->anims[ai].n);
		x = ui_right(a, x, ui_fill(a, TEXT_STATUS_FRAME, n1, n2));
	}
	if (a->msg) {
		const char *args[] = {a->msg_arg[0], a->msg_arg[1], a->msg_arg[2]};
		char buf[256];

		text_fill(buf, sizeof(buf), text_get(&a->text, a->msg), args, 3);
		left = ui_str(a, buf);
	} else if (a->seq.n || a->seq.count) {
		struct binding b = {0, a->seq.n, {{0, 0}}};
		char keys[96];

		memcpy(b.k, a->seq.k, sizeof(b.k));
		keys_show(&a->text, &b, keys, sizeof(keys));
		snprintf(n1, sizeof(n1), "%d", a->seq.count);
		left = ui_fill(a, a->seq.n ? TEXT_KEY_PENDING : TEXT_STATUS_COUNT,
		               a->seq.n ? keys : n1, NULL);
	} else if (a->cursor) {
		snprintf(n1, sizeof(n1), "%d", a->cx);
		snprintf(n2, sizeof(n2), "%d", a->cy);
		left = ui_fill(a, TEXT_STATUS_AT, n1, n2);
	}
	if (left && x > s.x + 1)
		ui_label(a, (struct rect){s.x + 1, s.y, x - s.x - 1, 1}, -1, left)
		    ->flags = a->msg ? IT_ON : 0;
}

static struct rect ui_box(const struct app *a, int w, int h) {
	w = w > a->cols - 2 ? a->cols - 2 : w;
	h = h > a->rows - 2 ? a->rows - 2 : h;
	w = w < 1 ? 1 : w;
	h = h < 1 ? 1 : h;
	return (struct rect){(a->cols - w) / 2, (a->rows - h) / 2, w, h};
}

static void ui_cmd(struct app *a, struct rect r, int cmd, int text) {
	struct item *it = ui_add(a, IT_CMD, r);

	it->a = cmd;
	it->text = text;
}

static void ui_ok_cancel(struct app *a, struct rect b, int ok, int okt) {
	int w = ui_cells(ui_tx(a, okt)) + 4,
	    cw = ui_cells(ui_tx(a, TEXT_DIALOG_CANCEL)) + 4;
	int y = b.y + b.h - 2;

	ui_cmd(a, (struct rect){b.x + b.w - w - cw - 3, y, cw, 1}, CMD_CANCEL,
	       TEXT_DIALOG_CANCEL);
	ui_cmd(a, (struct rect){b.x + b.w - w - 2, y, w, 1}, ok, okt);
}

static void ui_field(struct app *a, struct rect b, int y, int text, int f) {
	int lw = b.w / 3;
	struct item *it;

	ui_label(a, (struct rect){b.x + 2, y, lw - 2, 1}, text, NULL);
	it = ui_add(a, IT_FIELD, (struct rect){b.x + lw, y, b.w - lw - 2, 1});
	it->a = f;
	it->str = a->field[f].s;
	it->flags = a->focus == f ? IT_ON : 0;
}

static void ui_template_name(const struct app *a, int group, int i, char *out,
                             size_t n) {
	const struct template_hole *t = &templates_tundra[i];
	char num[2][16], lay[96] = "", one[32], k[16];
	const char *args[2] = {num[0], num[1]};
	int w = 0, h = 0;

	if (group == TEMPLATE_MINE) {
		snprintf(out, n, "%s", a->set.tmpl[i].name);
		return;
	}
	if (group == TEMPLATE_COMMON) {
		app_template_size(a, group, i, &w, &h);
		snprintf(num[0], sizeof(num[0]), "%d", w);
		snprintf(num[1], sizeof(num[1]), "%d", h);
		text_fill(out, n, ui_tx(a, TEXT_TEMPLATE_SIZE), args, 2);
		return;
	}
	if (!t->n) {
		snprintf(out, n, "%s", ui_tx(a, TEXT_TEMPLATE_EMPTY));
		return;
	}
	for (int l = 0; l < t->n; l++) {
		int nh = t->lay[l][0], nv = t->lay[l][1];
		size_t len = strlen(lay);

		snprintf(num[0], sizeof(num[0]), "%d", nh ? nh : nv);
		snprintf(num[1], sizeof(num[1]), "%d", nv);
		text_fill(one, sizeof(one),
		          ui_tx(a, !nv   ? TEXT_TEMPLATE_H
		                   : !nh ? TEXT_TEMPLATE_V
		                         : TEXT_TEMPLATE_HV),
		          args, 2);
		snprintf(lay + len, sizeof(lay) - len, "%s%s", l ? ", " : "", one);
	}
	snprintf(k, sizeof(k), "%d", i);
	args[0] = k;
	args[1] = lay;
	text_fill(out, n, ui_tx(a, TEXT_TEMPLATE_FREE), args, 2);
}

static void ui_template(struct app *a, struct rect c, int y, int group, int i) {
	struct item *it = ui_add(a, IT_TEMPLATE, (struct rect){c.x, y, c.w, 1});
	char name[160];
	int w = 0, h = 0;

	ui_template_name(a, group, i, name, sizeof(name));
	it->a = group;
	it->b = i;
	it->str = ui_str(a, name);
	app_template_size(a, group, i, &w, &h);
	if (a->dlg == DLG_SETTINGS)
		it->flags = i == a->tsel ? IT_ON : 0;
	else
		it->flags =
		    atoi(a->field[0].s) == w && atoi(a->field[1].s) == h ? IT_ON : 0;
}

static void ui_scales(struct app *a, struct rect c, int *y) {
	char num[8], buf[16];
	const char *args[] = {num};
	int lw = ui_cells(ui_tx(a, TEXT_TEMPLATE_SCALE)) + 1, x = c.x + lw;
	int w = (c.w - lw) / TEMPLATE_SCALE_MAX;

	ui_label(a, (struct rect){c.x, *y, lw, 1}, TEXT_TEMPLATE_SCALE, NULL);
	w = w < 3 ? 3 : w > 5 ? 5 : w;
	for (int k = 1; k <= TEMPLATE_SCALE_MAX && x + w <= c.x + c.w;
	     k++, x += w) {
		struct item *it = ui_add(a, IT_CHOICE, (struct rect){x, *y, w, 1});

		snprintf(num, sizeof(num), "%d", k);
		text_fill(buf, sizeof(buf), ui_tx(a, TEXT_TEMPLATE_TIMES), args, 1);
		it->a = PROP_TEMPLATE_SCALE;
		it->b = k;
		it->str = ui_str(a, buf);
		it->flags = a->set.tmpl_scale == k ? IT_ON : 0;
	}
	(*y)++;
}

static void ui_templates(struct app *a, struct rect r) {
	static const int groups[TEMPLATE_GROUPS] = {
	    TEXT_TEMPLATE_MINE, TEXT_TEMPLATE_TUNDRA, TEXT_TEMPLATE_COMMON};
	struct rect c = {r.x + 16, r.y, r.w - 18, r.h};
	int y = c.y, n = app_templates(a, a->page);
	struct item *it;

	if (r.h < 1 || c.w < 10)
		return;
	for (int g = 0; g < TEMPLATE_GROUPS && g < r.h; g++) {
		it = ui_add(a, IT_PAGE, (struct rect){r.x + 1, r.y + g, 14, 1});
		it->a = g;
		it->text = groups[g];
		it->flags = a->page == g ? IT_ON : 0;
	}
	if (a->page == TEMPLATE_TUNDRA)
		ui_scales(a, c, &y);
	if (!n && ui_row(c, y))
		ui_label(a, (struct rect){c.x, y, c.w, 1}, TEXT_TEMPLATE_NONE, NULL)
		    ->flags = IT_OFF;
	for (int i = a->dscroll < n ? a->dscroll : 0; i < n && ui_row(c, y); i++)
		ui_template(a, c, y++, a->page, i);
}

static void ui_settings(struct app *a, struct rect b) {
	static const int pages[PAGE_COUNT] = {
	    TEXT_SETTINGS_GENERAL, TEXT_SETTINGS_PEN, TEXT_SETTINGS_INTERFACE,
	    TEXT_SETTINGS_TEMPLATES, TEXT_SETTINGS_KEYS};
	static const int styles[] = {BUTTONS_ICONS, BUTTONS_LABELS, BUTTONS_BOTH};
	static const int style_texts[] = {TEXT_SETTINGS_ICONS, TEXT_SETTINGS_LABELS,
	                                  TEXT_SETTINGS_BOTH};
	struct rect c = {b.x + 18, b.y + 2, b.w - 20, b.h - 5};
	int y = c.y;
	struct item *it;

	ui_label(a, (struct rect){b.x + 2, b.y, b.w - 4, 1}, TEXT_SETTINGS_TITLE,
	         NULL);
	for (int p = 0; p < PAGE_COUNT; p++) {
		it = ui_add(a, IT_PAGE, (struct rect){b.x + 1, b.y + 2 + p, 16, 1});
		it->a = p;
		it->text = pages[p];
		it->flags = a->page == p ? IT_ON : 0;
	}
	switch (a->page) {
	case PAGE_GENERAL:
		ui_label(a, (struct rect){c.x, y++, c.w, 1}, TEXT_SETTINGS_LANGUAGE,
		         NULL);
		for (int l = 0; l < text_nlangs && ui_row(c, y); l++) {
			it = ui_add(a, IT_CHOICE, (struct rect){c.x, y++, c.w, 1});
			it->a = PROP_LANG;
			it->b = l;
			it->str = a->langs ? a->langs[l] : "";
			it->flags = a->set.lang == l ? IT_ON : 0;
		}
		break;
	case PAGE_PEN:
		ui_pcheck(a, c, &y, PROP_PRESSURE_SIZE, TEXT_SETTINGS_PRESSURE_SIZE);
		ui_pcheck(a, c, &y, PROP_PRESSURE_DENSITY,
		          TEXT_SETTINGS_PRESSURE_DENSITY);
		ui_pcheck(a, c, &y, PROP_TILT, TEXT_SETTINGS_TILT);
		break;
	case PAGE_INTERFACE: {
		static const int cmds[] = {CMD_WS_NEW, CMD_WS_DUP, CMD_WS_RENAME,
		                           CMD_WS_DEL, CMD_WS_EDIT};
		static const int texts[] = {
		    TEXT_SETTINGS_WS_NEW, TEXT_SETTINGS_WS_DUP, TEXT_SETTINGS_WS_RENAME,
		    TEXT_SETTINGS_WS_DEL, TEXT_SETTINGS_WS_EDIT};
		int x = c.x;

		ui_label(a, (struct rect){c.x, y++, c.w, 1}, TEXT_SETTINGS_BUTTONS,
		         NULL);
		ui_choices(a, c, &y, PROP_BUTTONS, styles, style_texts, 3);
		y++;
		ui_label(a, (struct rect){c.x, y++, c.w, 1}, TEXT_SETTINGS_WORKSPACES,
		         NULL);
		for (int i = 0; i < a->set.nws && y < c.y + c.h - 2; i++) {
			it = ui_add(a, IT_WSROW, (struct rect){c.x, y++, c.w, 1});
			it->a = i;
			it->str = a->set.w[i].name;
			it->flags = i == a->set.ws ? IT_ON : 0;
		}
		y = c.y + c.h - 2;
		for (int i = 0; i < 5; i++) {
			int w = ui_cells(ui_tx(a, texts[i])) + 2;

			if (x > c.x && x + w > c.x + c.w) {
				x = c.x;
				y++;
			}
			ui_cmd(a, (struct rect){x, y, w > c.w ? c.w : w, 1}, cmds[i],
			       texts[i]);
			x += w + 1;
		}
		break;
	}
	case PAGE_TEMPLATES: {
		static const int cmds[] = {CMD_TEMPLATE_NEW, CMD_TEMPLATE_EDIT,
		                           CMD_TEMPLATE_DEL};
		static const int texts[] = {TEXT_TEMPLATE_NEW, TEXT_TEMPLATE_EDIT,
		                            TEXT_TEMPLATE_DEL};
		int n = a->set.ntmpl, x = c.x;

		if (!n)
			ui_label(a, (struct rect){c.x, y, c.w, 1}, TEXT_TEMPLATE_NONE, NULL)
			    ->flags = IT_OFF;
		for (int i = a->dscroll < n ? a->dscroll : 0;
		     i < n && y < c.y + c.h - 2; i++)
			ui_template(a, c, y++, TEMPLATE_MINE, i);
		y = c.y + c.h - 2;
		for (int i = 0; i < 3; i++) {
			int w = ui_cells(ui_tx(a, texts[i])) + 2;

			ui_cmd(a, (struct rect){x, y, w > c.w ? c.w : w, 1}, cmds[i],
			       texts[i]);
			x += w + 1;
		}
		break;
	}
	case PAGE_KEYS: {
		int skip = a->dscroll, lw = c.w / 2;

		for (int act = 0; act < ACT_COUNT && y < c.y + c.h - 1; act++) {
			struct binding bs[8];
			char buf[160];
			size_t k = 0;
			int nb;

			if (skip-- > 0)
				continue;
			nb = keys_of(&a->set.keys, act, bs, 8);
			buf[0] = 0;
			for (int i = 0; i < nb && k < sizeof(buf) - 1; i++) {
				char one[64];

				keys_show(&a->text, &bs[i], one, sizeof(one));
				k += (size_t)snprintf(buf + k, sizeof(buf) - k, "%s%s",
				                      i ? ", " : "", one);
				if (k >= sizeof(buf))
					k = sizeof(buf) - 1;
			}
			it = ui_add(a, IT_KEYROW, (struct rect){c.x, y++, c.w, 1});
			it->a = act;
			it->text = act_texts[act];
			it->str = a->capture == act
			              ? ui_tx(a, TEXT_SETTINGS_PRESS)
			              : ui_str(a, nb ? buf : ui_tx(a, TEXT_SETTINGS_NONE));
			it->b = lw;
			it->flags = a->capture == act ? IT_ON : 0;
		}
		y = c.y + c.h - 1;
		ui_cmd(a,
		       (struct rect){c.x, y,
		                     ui_cells(ui_tx(a, TEXT_SETTINGS_RESET)) + 2, 1},
		       CMD_KEYS_RESET, TEXT_SETTINGS_RESET);
		if (a->capture >= 0)
			ui_cmd(a,
			       (struct rect){c.x + c.w / 2, y,
			                     ui_cells(ui_tx(a, TEXT_SETTINGS_NONE)) + 2, 1},
			       CMD_KEYS_NONE, TEXT_SETTINGS_NONE);
		break;
	}
	}
	{
		int w = ui_cells(ui_tx(a, TEXT_DIALOG_OK)) + 4;

		ui_cmd(a, (struct rect){b.x + b.w - w - 2, b.y + b.h - 2, w, 1}, CMD_OK,
		       TEXT_DIALOG_OK);
	}
}

static void ui_dialog(struct app *a) {
	struct rect b;
	int y;

	a->idlg = a->nit;
	switch (a->dlg) {
	case DLG_NEW: {
		int sw = ui_cells(ui_tx(a, TEXT_TEMPLATE_SAVE)) + 2, room;

		b = ui_box(a, 64, 25);
		room = b.w - ui_cells(ui_tx(a, TEXT_DIALOG_OK)) -
		       ui_cells(ui_tx(a, TEXT_DIALOG_CANCEL)) - 16;
		ui_area(a, b, AREA_DIALOG);
		ui_label(a, (struct rect){b.x + 2, b.y + 1, b.w - 4, 1},
		         TEXT_DIALOG_NEW, NULL);
		ui_field(a, b, b.y + 3, TEXT_DIALOG_WIDTH, 0);
		ui_field(a, b, b.y + 4, TEXT_DIALOG_HEIGHT, 1);
		ui_templates(a, (struct rect){b.x, b.y + 6, b.w, b.h - 9});
		if (room > 0)
			ui_cmd(
			    a,
			    (struct rect){b.x + 2, b.y + b.h - 2, sw < room ? sw : room, 1},
			    CMD_TEMPLATE_SAVE, TEXT_TEMPLATE_SAVE);
		ui_ok_cancel(a, b, CMD_OK, TEXT_DIALOG_OK);
		break;
	}
	case DLG_TEMPLATE:
		b = ui_box(a, 48, 9);
		ui_area(a, b, AREA_DIALOG);
		ui_label(a, (struct rect){b.x + 2, b.y + 1, b.w - 4, 1},
		         TEXT_TEMPLATE_TITLE, NULL);
		ui_field(a, b, b.y + 3, TEXT_DIALOG_NAME, 0);
		ui_field(a, b, b.y + 4, TEXT_DIALOG_WIDTH, 1);
		ui_field(a, b, b.y + 5, TEXT_DIALOG_HEIGHT, 2);
		ui_ok_cancel(a, b, CMD_OK, TEXT_DIALOG_OK);
		break;
	case DLG_RENAME:
	case DLG_TIME:
		b = ui_box(a, 48, 7);
		ui_area(a, b, AREA_DIALOG);
		ui_label(a, (struct rect){b.x + 2, b.y + 1, b.w - 4, 1},
		         a->dlg == DLG_TIME ? TEXT_ACT_FRAME_TIME : TEXT_DIALOG_RENAME,
		         NULL);
		ui_field(a, b, b.y + 3,
		         a->dlg == DLG_TIME ? TEXT_DIALOG_TIME : TEXT_DIALOG_NAME, 0);
		ui_ok_cancel(a, b, CMD_OK, TEXT_DIALOG_OK);
		break;
	case DLG_CYCLE: {
		static const int dirs[] = {1, -1};
		static const int dir_texts[] = {TEXT_DIALOG_FORWARD,
		                                TEXT_DIALOG_BACKWARD};
		struct rect c;

		b = ui_box(a, 52, 9 + a->doc->nramps);
		ui_area(a, b, AREA_DIALOG);
		ui_label(a, (struct rect){b.x + 2, b.y + 1, b.w - 4, 1},
		         TEXT_DIALOG_CYCLE, NULL);
		y = b.y + 3;
		c = (struct rect){b.x + 2, y, b.w - 4, b.h - 6};
		for (int r = 0; r < a->doc->nramps && ui_row(c, y); r++) {
			struct item *it =
			    ui_add(a, IT_RAMP, (struct rect){c.x, y++, c.w, 1});

			it->a = r;
			it->str = a->doc->ramps[r].name;
			it->flags = r == a->ramp ? IT_ON : 0;
		}
		ui_choices(a, c, &y, PROP_DIR, dirs, dir_texts, 2);
		ui_field(a, b, y++, TEXT_DIALOG_TIME, 0);
		ui_field(a, b, y++, TEXT_DIALOG_NAME, 1);
		ui_ok_cancel(a, b, CMD_OK, TEXT_DIALOG_OK);
		break;
	}
	case DLG_IMPORT:
		b = ui_box(a, 52, 10);
		ui_area(a, b, AREA_DIALOG);
		ui_label(a, (struct rect){b.x + 2, b.y + 1, b.w - 4, 1}, -1,
		         ui_fill(a, TEXT_DIALOG_IMPORT, app_base(a->img_from), NULL));
		ui_label(a, (struct rect){b.x + 2, b.y + 3, b.w - 4, 1}, -1,
		         ui_fill(a, TEXT_DIALOG_IMAGE, ui_int(a, a->img->w),
		                 ui_int(a, a->img->h)));
		ui_field(a, b, b.y + 5, TEXT_DIALOG_CELL_W, 0);
		ui_field(a, b, b.y + 6, TEXT_DIALOG_CELL_H, 1);
		ui_ok_cancel(a, b, CMD_OK, TEXT_DIALOG_OK);
		break;
	case DLG_EXPORT: {
		static const int kinds[] = {EXPORT_PNG, EXPORT_SHEET, EXPORT_GIF,
		                            EXPORT_APNG, EXPORT_TOA};
		static const int kind_texts[] = {TEXT_DIALOG_PNG, TEXT_DIALOG_SHEET,
		                                 TEXT_DIALOG_GIF, TEXT_DIALOG_APNG,
		                                 TEXT_DIALOG_TOA};
		static const int alls[] = {0, 1};
		static const int all_texts[] = {TEXT_DIALOG_SHEET_ANIM,
		                                TEXT_DIALOG_SHEET_ALL};
		int sheet = a->exp_kind == EXPORT_SHEET;
		struct rect c;

		b = ui_box(a, 56, 7 + sheet + a->nfields);
		ui_area(a, b, AREA_DIALOG);
		ui_label(a, (struct rect){b.x + 2, b.y + 1, b.w - 4, 1},
		         TEXT_DIALOG_EXPORT, NULL);
		y = b.y + 3;
		c = (struct rect){b.x + 2, y, b.w - 4, b.h - 5};
		ui_choices(a, c, &y, PROP_EXPORT_KIND, kinds, kind_texts, EXPORT_KINDS);
		if (sheet)
			ui_choices(a, c, &y, PROP_EXPORT_ALL, alls, all_texts, 2);
		if (a->nfields > 0)
			ui_field(a, b, y++, TEXT_DIALOG_SCALE, 0);
		if (a->nfields > 1)
			ui_field(a, b, y++, TEXT_DIALOG_COLUMNS, 1);
		ui_ok_cancel(a, b, CMD_OK, TEXT_DIALOG_EXPORT);
		break;
	}
	case DLG_DISCARD:
		b = ui_box(a, 56, 6);
		ui_area(a, b, AREA_DIALOG);
		ui_label(a, (struct rect){b.x + 2, b.y + 1, b.w - 4, 1}, -1,
		         ui_fill(a, TEXT_DIALOG_DISCARD,
		                 app_shown(a) ? app_shown(a)
		                              : ui_tx(a, TEXT_DIALOG_UNTITLED),
		                 NULL));
		ui_ok_cancel(a, b, CMD_DISCARD, TEXT_DIALOG_DISCARD_YES);
		break;
	case DLG_ABOUT:
		b = ui_box(a, 64, 6);
		ui_area(a, b, AREA_DIALOG);
		ui_label(a, (struct rect){b.x + 2, b.y + 1, b.w - 4, 1}, -1,
		         ui_fill(a, TEXT_DIALOG_ABOUT, TESSEL_VERSION, NULL));
		ui_cmd(a,
		       (struct rect){b.x + b.w - 8, b.y + b.h - 2,
		                     ui_cells(ui_tx(a, TEXT_DIALOG_OK)) + 4, 1},
		       CMD_OK, TEXT_DIALOG_OK);
		break;
	case DLG_KEYS: {
		int lw;

		b = ui_box(a, 72, a->rows - 4);
		ui_area(a, b, AREA_DIALOG);
		ui_label(a, (struct rect){b.x + 2, b.y + 1, b.w - 4, 1}, TEXT_ACT_KEYS,
		         NULL);
		lw = (b.w - 4) / 2;
		y = b.y + 3;
		for (int act = a->dscroll; act < ACT_COUNT && y < b.y + b.h - 3;
		     act++) {
			const char *k = ui_keys_of(a, act);

			if (!*k)
				continue;
			ui_label(a, (struct rect){b.x + 2, y, lw, 1}, act_texts[act], NULL);
			ui_label(a, (struct rect){b.x + 2 + lw, y++, lw, 1}, -1, k);
		}
		ui_cmd(a,
		       (struct rect){b.x + b.w - 8, b.y + b.h - 2,
		                     ui_cells(ui_tx(a, TEXT_DIALOG_OK)) + 4, 1},
		       CMD_OK, TEXT_DIALOG_OK);
		break;
	}
	case DLG_SETTINGS:
		b = ui_box(a, 76, 24);
		ui_area(a, b, AREA_DIALOG);
		ui_settings(a, b);
		break;
	default:
		break;
	}
}

void ui_build(struct app *a) {
	const struct layout *l;
	struct item *it;

	a->nit = 0;
	a->npool = 0;
	a->idlg = a->imenu = -1;
	if (!a->doc || a->cols < 1 || a->rows < 1)
		return;
	app_trace_sync(a);
	l = &a->set.w[a->set.ws].lay;
	layout_place(l, a->cols, a->rows, &a->place);
	ui_menubar(a);
	ui_bar(a);
	it = ui_add(a, IT_CANVAS, a->place.canvas);
	it->a = a->ed.frame;
	for (int g = 0; g < l->ngroups; g++)
		if (l->g[g].dock != DOCK_FLOAT)
			ui_group(a, g);
	for (int g = 0; g < l->ngroups; g++)
		if (l->g[g].dock == DOCK_FLOAT)
			ui_group(a, g);
	ui_status(a);
	if (a->edit)
		ui_edges(a);
	if (a->menu >= 0)
		ui_dropdown(a);
	if (a->popup)
		ui_popup(a);
	if (a->dlg != DLG_NONE)
		ui_dialog(a);
	ui_hot(a);
}

const struct item *ui_hit(const struct app *a, int x, int y) {
	for (int i = a->nit - 1; i >= 0; i--)
		if (ui_in(a->it[i].r, x, y))
			return &a->it[i];
	return NULL;
}

static int ui_slider_value(const struct app *a, const struct item *it, int x) {
	int lo, hi, w = it->r.w - 1;

	app_prop_range(a, it->a, &lo, &hi);
	x -= it->r.x;
	x = x < 0 ? 0 : x > w ? w : x;
	return w < 1 ? lo : lo + (x * (hi - lo) + w / 2) / w;
}

static struct ev ui_ev(const struct app *a, const struct pev *p, int kind) {
	struct ev ev;

	memset(&ev, 0, sizeof(ev));
	ev.kind = kind;
	app_doc_at(a, p->x, p->y, &ev.x, &ev.y);
	ev.button = a->drag_b;
	ev.mods = p->mods & KEY_SHIFT ? MOD_SHIFT : 0;
	ev.axes = p->axes;
	ev.pressure = p->pressure;
	ev.tilt_x = p->tilt_x;
	ev.tilt_y = p->tilt_y;
	ev.eraser = p->eraser;
	return ev;
}

static int ui_dialog_click(struct app *a, const struct item *it, int x) {
	switch (it->kind) {
	case IT_CMD:
		return app_cmd(a, it->a);
	case IT_FIELD:
		a->focus = it->a;
		return 0;
	case IT_PAGE:
		a->page = it->a;
		a->dscroll = 0;
		a->capture = -1;
		return 0;
	case IT_CHOICE:
		app_set_prop(a, it->a, it->b);
		if (it->a < PROP_DIR)
			a->req = REQ_SETTINGS;
		return 0;
	case IT_CHECK:
		app_set_prop(a, it->a, !app_prop(a, it->a));
		a->req = REQ_SETTINGS;
		return 0;
	case IT_RAMP:
		a->ramp = it->a;
		return 0;
	case IT_WSROW:
		a->set.ws = it->a;
		a->req = REQ_SETTINGS;
		app_resize(a, a->cols, a->rows, a->cw, a->ch);
		return 0;
	case IT_KEYROW:
		a->capture = it->a;
		a->ncap = 0;
		return 0;
	case IT_TEMPLATE:
		if (a->dlg == DLG_SETTINGS)
			a->tsel = it->b;
		else
			app_template(a, it->a, it->b);
		return 0;
	}
	(void)x;
	return 0;
}

static int ui_edit_down(struct app *a, const struct item *it,
                        const struct pev *ev, int cx, int cy) {
	struct layout *l = &a->set.w[a->set.ws].lay;

	if (a->popup) {
		if (it && it->kind == IT_ENTRY && it - a->it > a->imenu)
			return layout_bar_toggle(l, it->act);
		a->popup = 0;
		return 0;
	}
	if (ev->button == 1 && ui_in(a->place.bar, cx, cy)) {
		a->popup = 1;
		return 0;
	}
	if (!it)
		return 0;
	if (it->kind == IT_BUTTON && it->act == ACT_LAYOUT_DONE)
		return app_act(a, ACT_LAYOUT_DONE, 1);
	if ((it->kind == IT_BUTTON || it->kind == IT_SEP) &&
	    ui_in(a->place.bar, cx, cy))
		return layout_bar_remove(l, it->b);
	if (it->kind == IT_TAB) {
		a->drag = DRAG_TAB;
		a->drag_a = l->g[it->a].tabs[it->b];
		a->px = cx;
		a->py = cy;
		memset(&a->drop, 0, sizeof(a->drop));
		return 0;
	}
	if (it->kind == IT_EDGE) {
		a->drag = DRAG_EDGE;
		a->drag_a = it->a;
		return 0;
	}
	return 0;
}

static int ui_down(struct app *a, const struct item *it, const struct pev *ev,
                   int cx, int cy) {
	struct ed *e = &a->ed;
	struct doc *d = a->doc;
	struct layout *l = &a->set.w[a->set.ws].lay;
	struct ev de;
	int x, y;

	switch (it->kind) {
	case IT_MENU:
		a->menu = it->a;
		return 0;
	case IT_BUTTON:
	case IT_VARIANT:
		return app_act(a, it->act, 1);
	case IT_CHECK:
		if (it->act >= 0)
			return app_act(a, it->act, 1);
		return app_set_prop(a, it->a, !app_prop(a, it->a));
	case IT_TAB:
		l->g[it->a].active = it->b;
		return 0;
	case IT_TOOL:
		return app_act(a, app_tool_act(a->group_tool[it->a]), 1);
	case IT_SLIDER:
		a->drag = DRAG_SLIDER;
		a->drag_b = it->a;
		return app_set_prop(a, it->a, ui_slider_value(a, it, cx));
	case IT_CHOICE:
		return app_set_prop(a, it->a, it->b);
	case IT_SWATCH:
		if (it->b >= 0)
			return 0;
		if (ev->button == 1) {
			e->color[1] = it->a;
		} else if (ev->mods & KEY_SHIFT) {
			a->lo = e->color[0] < it->a ? e->color[0] : it->a;
			a->hi = e->color[0] < it->a ? it->a : e->color[0];
		} else {
			e->color[0] = it->a;
			a->lo = a->hi = it->a;
		}
		return 0;
	case IT_THEME:
		return app_pick_theme(a, it->a);
	case IT_LAYER:
		return ed_layer(e, it->a);
	case IT_EYE:
	case IT_LOCK:
		if (ed_ready(e) < 0)
			return -2;
		return doc_layer_flags(
		    d, it->a,
		    d->layers[it->a].flags ^
		        (it->kind == IT_EYE ? DOC_HIDDEN : DOC_LOCKED));
	case IT_ANIM:
		return ed_frame(e, it->a < 0 ? 0 : d->anims[it->a].first);
	case IT_RAMP:
		e->ramp = it->a;
		return 0;
	case IT_FRAME:
		a->drag = DRAG_FRAME;
		a->drag_a = it->a;
		return ed_frame(e, it->a);
	case IT_PREVIEW:
		return app_act(a, ACT_PLAY, 1);
	case IT_REF:
		if (a->ref_pick && ev->button != 2)
			return app_ref_pick(a, ui_px(a, it->r), ev->x, ev->y);
		if (it->a) {
			const struct ref *r = app_ref_shown(a);
			int z, x, y;

			app_ref_view(a, r, ui_px(a, it->r), &z, &x, &y);
			a->ref_zoom = z;
			a->ref_x = x - it->r.x * a->cw;
			a->ref_y = y - it->r.y * a->ch;
			a->drag = DRAG_REF;
			a->px = ev->x;
			a->py = ev->y;
		}
		return 0;
	case IT_CANVAS:
		if (ev->button == 2) {
			a->drag = DRAG_PAN;
			a->px = ev->x;
			a->py = ev->y;
			return 0;
		}
		a->cursor = 0;
		if (app_doc_at(a, ev->x, ev->y, &x, &y)) {
			a->cx = x;
			a->cy = y;
		}
		a->drag = DRAG_STROKE;
		a->drag_b = ev->button == 1;
		de = ui_ev(a, ev, EV_DOWN);
		return ed_event(e, &de);
	}
	(void)cy;
	return 0;
}

static int ui_move(struct app *a, const struct pev *ev, int cx, int cy) {
	struct layout *l = &a->set.w[a->set.ws].lay;
	struct ev de;

	switch (a->drag) {
	case DRAG_STROKE:
		de = ui_ev(a, ev, EV_MOVE);
		return ed_event(&a->ed, &de);
	case DRAG_REF:
		a->ref_x += ev->x - a->px;
		a->ref_y += ev->y - a->py;
		a->px = ev->x;
		a->py = ev->y;
		return 0;
	case DRAG_PAN:
		a->ox += ev->x - a->px;
		a->oy += ev->y - a->py;
		a->px = ev->x;
		a->py = ev->y;
		a->fit = 0;
		return 0;
	case DRAG_SLIDER:
		for (int i = 0; i < a->nit; i++)
			if (a->it[i].kind == IT_SLIDER && a->it[i].a == a->drag_b)
				return app_set_prop(a, a->drag_b,
				                    ui_slider_value(a, &a->it[i], cx));
		return 0;
	case DRAG_TAB:
		layout_drop_at(l, &a->place, a->drag_a, cx, cy, &a->drop);
		return 0;
	case DRAG_EDGE:
		layout_resize(l, &a->place, a->drag_a, cx, cy);
		layout_place(l, a->cols, a->rows, &a->place);
		return 0;
	}
	return 0;
}

static int ui_up(struct app *a, const struct pev *ev, int cx, int cy) {
	struct layout *l = &a->set.w[a->set.ws].lay;
	int drag = a->drag, rc = 0;
	struct ev de;

	a->drag = DRAG_NONE;
	switch (drag) {
	case DRAG_STROKE:
		de = ui_ev(a, ev, EV_UP);
		return ed_event(&a->ed, &de);
	case DRAG_TAB:
		if ((cx != a->px || cy != a->py) &&
		    layout_drop_at(l, &a->place, a->drag_a, cx, cy, &a->drop))
			rc = layout_move(l, a->drag_a, &a->drop);
		memset(&a->drop, 0, sizeof(a->drop));
		app_resize(a, a->cols, a->rows, a->cw, a->ch);
		return rc;
	case DRAG_EDGE:
		app_resize(a, a->cols, a->rows, a->cw, a->ch);
		return 0;
	case DRAG_FRAME: {
		const struct item *it;
		int ai = app_anim(a);

		ui_build(a);
		it = ui_hit(a, cx, cy);
		if (!it || it->kind != IT_FRAME || it->a == a->drag_a || ai < 0 ||
		    ed_ready(&a->ed) < 0)
			return 0;
		rc = doc_frame_move(a->doc, ai, a->drag_a - a->doc->anims[ai].first,
		                    it->a - a->doc->anims[ai].first);
		if (rc >= 0)
			a->ed.frame = it->a;
		return rc;
	}
	}
	return 0;
}

static int ui_wheel(struct app *a, const struct item *it,
                    const struct pev *ev) {
	const struct layout *l = &a->set.w[a->set.ws].lay;

	if (a->dlg == DLG_SETTINGS || a->dlg == DLG_KEYS || a->dlg == DLG_NEW) {
		int top = a->dlg == DLG_NEW ? app_templates(a, a->page) - 1
		          : a->dlg == DLG_SETTINGS && a->page == PAGE_TEMPLATES
		              ? a->set.ntmpl - 1
		              : ACT_COUNT - 1;

		a->dscroll -= ev->wheel;
		a->dscroll = a->dscroll > top ? top : a->dscroll;
		a->dscroll = a->dscroll < 0 ? 0 : a->dscroll;
		return 0;
	}
	if (a->dlg != DLG_NONE)
		return 0;
	for (int g = 0; g < l->ngroups; g++) {
		int p = l->g[g].tabs[l->g[g].active];

		if (a->pover[p] > 0 &&
		    ui_in(layout_body(&a->place, g), ev->x / a->cw, ev->y / a->ch)) {
			a->pscroll[p] -= ev->wheel;
			a->pscroll[p] = a->pscroll[p] < 0             ? 0
			                : a->pscroll[p] > a->pover[p] ? a->pover[p]
			                                              : a->pscroll[p];
			return 0;
		}
	}
	if (!it)
		return 0;
	if (it->kind == IT_REF) {
		for (int i = 0; i < (ev->wheel < 0 ? -ev->wheel : ev->wheel); i++)
			app_ref_zoom(a, ui_px(a, it->r), ev->wheel > 0, ev->x, ev->y);
		return 0;
	}
	if (it->kind == IT_CANVAS) {
		int z = a->zoom;

		for (int i = 0;
		     i < (ev->wheel < 0 ? -ev->wheel : ev->wheel) && z <= APP_ZOOM_MAX;
		     i++)
			z = ev->wheel > 0 ? z * 2 : z / 2;
		app_zoom(a, z, ev->x, ev->y);
		return 0;
	}
	if (it->kind == IT_FRAME ||
	    ui_in(a->place.dock[DOCK_BOTTOM], ev->x / a->cw, ev->y / a->ch)) {
		a->scroll -= ev->wheel * 6;
		a->scroll = a->scroll < 0 ? 0 : a->scroll;
	}
	return 0;
}

int app_pointer(struct app *a, const struct pev *ev) {
	int cx, cy;
	const struct item *it;

	if (!a->doc || a->cols < 1)
		return -2;
	a->hover = ev->kind != PEV_LEAVE;
	if (!a->hover)
		return 0;
	a->hx = ev->x;
	a->hy = ev->y;
	cx = ev->x / a->cw;
	cy = ev->y / a->ch;
	ui_build(a);
	it = ui_hit(a, cx, cy);
	if (ev->kind == PEV_WHEEL)
		return ui_wheel(a, it, ev);
	if (ev->kind == PEV_MOVE)
		return ui_move(a, ev, cx, cy);
	if (ev->kind == PEV_UP)
		return ui_up(a, ev, cx, cy);
	a->msg = 0;
	if (a->drag != DRAG_NONE)
		return 0;
	if (a->dlg != DLG_NONE)
		return it && it - a->it > a->idlg ? ui_dialog_click(a, it, cx) : 0;
	if (a->menu >= 0) {
		int menu = a->menu;

		a->menu = -1;
		if (it && it->kind == IT_ENTRY && it - a->it > a->imenu)
			return app_act(a, it->act, 1);
		if (it && it->kind == IT_WS && it - a->it > a->imenu) {
			a->set.ws = it->a;
			a->req = REQ_SETTINGS;
			app_resize(a, a->cols, a->rows, a->cw, a->ch);
			return 0;
		}
		if (it && it->kind == IT_MENU && it->a != menu)
			a->menu = it->a;
		return 0;
	}
	if (a->edit)
		return ui_edit_down(a, it, ev, cx, cy);
	return it ? ui_down(a, it, ev, cx, cy) : 0;
}
