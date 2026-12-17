#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "app.h"
#include "ase.h"
#include "decode.h"
#include "export.h"
#include "import.h"
#include "project.h"

static const int app_groups[TG_COUNT][3] = {
    {TOOL_PENCIL, TOOL_DITHER, TOOL_SHADE},
    {TOOL_ERASER, -1, -1},
    {TOOL_LINE, TOOL_RECT, TOOL_ELLIPSE},
    {TOOL_FILL, TOOL_REPLACE, -1},
    {TOOL_PICK, -1, -1},
    {TOOL_SELECT, TOOL_WAND, -1},
};

static const int app_tool_acts[] = {
    ACT_TOOL_PENCIL,  ACT_TOOL_ERASER, ACT_TOOL_LINE,   ACT_TOOL_RECT,
    ACT_TOOL_ELLIPSE, ACT_TOOL_FILL,   ACT_TOOL_PICK,   ACT_TOOL_REPLACE,
    ACT_TOOL_SELECT,  ACT_TOOL_WAND,   ACT_TOOL_DITHER, ACT_TOOL_SHADE,
};

#define APP_NTOOLS (int)(sizeof(app_tool_acts) / sizeof(app_tool_acts[0]))

const char *app_act_name(int act) {
	return text_keys[act_texts[act]] + strlen("act.");
}

int app_tool_act(int tool) {
	return tool >= 0 && tool < APP_NTOOLS ? app_tool_acts[tool] : -1;
}

int app_tool_group(int tool) {
	for (int g = 0; g < TG_COUNT; g++)
		for (int i = 0; i < 3; i++)
			if (app_groups[g][i] == tool)
				return g;
	return -1;
}

void app_say3(struct app *a, int text, const char *arg1, const char *arg2,
              const char *arg3) {
	a->msg = text;
	snprintf(a->msg_arg[0], APP_ARG, "%s", arg1 ? arg1 : "");
	snprintf(a->msg_arg[1], APP_ARG, "%s", arg2 ? arg2 : "");
	snprintf(a->msg_arg[2], APP_ARG, "%s", arg3 ? arg3 : "");
}

void app_say(struct app *a, int text, const char *arg1, const char *arg2) {
	app_say3(a, text, arg1, arg2, NULL);
}

static void app_pen(struct app *a) {
	a->ed.pen_size = a->set.pressure_size;
	a->ed.pen_density = a->set.pressure_density;
	a->ed.pen_tilt = a->set.tilt;
}

static void app_settings_err(struct app *a, const struct settings *s) {
	char line[16], detail[APP_ARG];
	const char *arg[1];

	snprintf(line, sizeof(line), "%d", s->err_line);
	if (s->err == SETTINGS_SYNTAX) {
		snprintf(detail, sizeof(detail), "%s", s->err_text);
	} else if (s->err == SETTINGS_CLASH) {
		arg[0] =
		    s->err_act >= 0 ? text_get(&a->text, act_texts[s->err_act]) : "";
		text_fill(detail, sizeof(detail),
		          text_get(&a->text, TEXT_ERR_SETTING_CLASH), arg, 1);
	} else {
		snprintf(detail, sizeof(detail), "%s",
		         text_get(&a->text, s->err == SETTINGS_KEY
		                                ? TEXT_ERR_SETTING_KEY
		                                : TEXT_ERR_SETTING_VALUE));
	}
	app_say(a, TEXT_ERR_SETTINGS, line, detail);
}

void app_theme_err(struct app *a, const char *path, const struct theme *t) {
	char line[16], detail[APP_ARG];
	const char *arg[1] = {t->err_text};

	snprintf(line, sizeof(line), "%d", t->err_line);
	if (t->err == THEME_SYNTAX)
		snprintf(detail, sizeof(detail), "%s", t->err_text);
	else if (t->err == THEME_TWICE)
		text_fill(detail, sizeof(detail),
		          text_get(&a->text, TEXT_ERR_THEME_TWICE), arg, 1);
	else
		snprintf(detail, sizeof(detail), "%s",
		         text_get(&a->text, t->err == THEME_BLOCK
		                                ? TEXT_ERR_THEME_BLOCK
		                                : TEXT_ERR_THEME_COLOR));
	app_say3(a, TEXT_ERR_THEME, path, line, detail);
}

int app_init(struct app *a, const char *settings, size_t len) {
	static struct settings bad;
	int failed = 0;

	memset(a, 0, sizeof(*a));
	a->menu = -1;
	a->capture = -1;
	a->zoom = 1;
	a->fit = 1;
	a->dir = 1;
	a->dialogs = 1;
	a->exp_scale = 1;
	a->trace_alpha = 128;
	a->tpick = -1;
	settings_init(&a->set);
	if (settings && settings_read(&a->set, settings, len) < 0) {
		bad = a->set;
		failed = 1;
		settings_init(&a->set);
	}
	if (text_load(&a->text, a->set.lang) < 0) {
		a->set.lang = 0;
		if (text_load(&a->text, 0) < 0)
			return -1;
	}
	if (!a->set.nws)
		settings_workspaces(&a->set, &a->text);
	if (failed)
		app_settings_err(a, &bad);
	if (!(a->langs = calloc((size_t)text_nlangs, sizeof(*a->langs))))
		return -1;
	for (int i = 0; i < text_nlangs; i++)
		text_name(i, a->langs[i], sizeof(a->langs[i]));
	for (int g = 0; g < TG_COUNT; g++)
		a->group_tool[g] = app_groups[g][0];
	return 0;
}

static void app_drop_import(struct app *a) {
	if (a->img) {
		image_free(a->img);
		free(a->img);
	}
	a->img = NULL;
	a->img_from[0] = 0;
}

void app_free(struct app *a) {
	app_drop_import(a);
	refs_clear(&a->refs);
	free(a->trace_px);
	a->trace_px = NULL;
	if (a->doc) {
		ed_free(&a->ed);
		doc_free(a->doc);
	}
	text_free(&a->text);
	free(a->other);
	free(a->it);
	free(a->langs);
	a->langs = NULL;
	a->doc = NULL;
	a->other = NULL;
	a->it = NULL;
}

int app_open(struct app *a, struct doc *d, const char *path) {
	struct clip clip = {0, 0, NULL};

	if (a->doc) {
		clip = a->ed.clip;
		a->ed.clip.px = NULL;
		ed_free(&a->ed);
		doc_free(a->doc);
	}
	a->doc = d;
	ed_init(&a->ed, d);
	a->ed.clip = clip;
	a->ed.color[0] = d->npal > 1;
	a->lo = a->hi = a->ed.color[0];
	a->ed.ramp = d->nramps ? 0 : -1;
	app_pen(a);
	snprintf(a->path, sizeof(a->path), "%s", path ? path : "");
	a->from[0] = 0;
	a->saved = doc_version(d);
	refs_clear(&a->refs);
	a->ref = a->ref_zoom = a->ref_pick = 0;
	a->trace[0] = 0;
	a->fit = 1;
	a->cx = a->cy = a->cursor = a->pen = a->visual = 0;
	a->playing = 0;
	a->scroll = 0;
	a->seen = -1;
	if (a->cols)
		app_resize(a, a->cols, a->rows, a->cw, a->ch);
	return 0;
}

int app_new_doc(struct app *a, int w, int h) {
	char path[APP_PATH];
	struct doc_color pal[17];
	struct doc *d;
	char name[DOC_LABEL + 1];
	const char *one[] = {"1"};
	int rc;

	memset(pal, 0, sizeof(pal));
	for (int i = 1; i < 17; i++) {
		uint32_t argb;

		pal[i].c.kind = TTOA_TERMINAL;
		pal[i].c.ref = (uint16_t)(i - 1);
		pal[i].c.alpha = 255;
		argb = theme_resolve(a->theme, &pal[i]);
		pal[i].c.r = (uint8_t)(argb >> 16);
		pal[i].c.g = (uint8_t)(argb >> 8);
		pal[i].c.b = (uint8_t)argb;
	}
	text_fill(name, sizeof(name), text_get(&a->text, TEXT_LAYERS_LAYER), one,
	          1);
	if ((rc = doc_new(&d, w, h, pal, 17, name)) < 0)
		return rc;
	snprintf(path, sizeof(path), "%s", a->dialogs ? "" : a->path);
	return app_open(a, d, path);
}

void app_theme(struct app *a, const struct theme *t) { a->theme = t; }

void app_dialogs(struct app *a, int on) { a->dialogs = on; }

void app_view_theme(struct app *a, struct theme *t) {
	free(a->other);
	a->other = t;
}

static struct layout *app_layout(struct app *a) {
	return &a->set.w[a->set.ws].lay;
}

static void app_fit(struct app *a) {
	struct rect c = a->place.canvas;
	int w = c.w * a->cw, h = c.h * a->ch, z;

	if (!a->doc || w <= 0 || h <= 0)
		return;
	z = w / a->doc->w < h / a->doc->h ? w / a->doc->w : h / a->doc->h;
	a->zoom = z < 1 ? 1 : z > APP_ZOOM_MAX ? APP_ZOOM_MAX : z;
	a->ox = (w - a->doc->w * a->zoom) / 2;
	a->oy = (h - a->doc->h * a->zoom) / 2;
}

void app_resize(struct app *a, int cols, int rows, int cw, int ch) {
	a->cols = cols;
	a->rows = rows;
	a->cw = cw < 1 ? 1 : cw;
	a->ch = ch < 1 ? 1 : ch;
	layout_place(app_layout(a), cols, rows, &a->place);
	if (a->fit)
		app_fit(a);
}

void app_zoom(struct app *a, int z, int px, int py) {
	int x0 = a->place.canvas.x * a->cw, y0 = a->place.canvas.y * a->ch;

	z = z < 1 ? 1 : z > APP_ZOOM_MAX ? APP_ZOOM_MAX : z;
	a->ox = px - x0 - (px - x0 - a->ox) * z / a->zoom;
	a->oy = py - y0 - (py - y0 - a->oy) * z / a->zoom;
	a->zoom = z;
	a->fit = 0;
}

static int app_floor(int n, int d) {
	return n >= 0 ? n / d : -((-n + d - 1) / d);
}

int app_doc_at(const struct app *a, int px, int py, int *x, int *y) {
	*x = app_floor(px - a->place.canvas.x * a->cw - a->ox, a->zoom);
	*y = app_floor(py - a->place.canvas.y * a->ch - a->oy, a->zoom);
	return *x >= 0 && *y >= 0 && *x < a->doc->w && *y < a->doc->h;
}

int app_modified(const struct app *a) {
	return a->doc && doc_version(a->doc) != a->saved;
}

int app_anim(const struct app *a) {
	int f = a->ed.frame;

	for (int i = 0; i < a->doc->nanims; i++)
		if (f >= a->doc->anims[i].first &&
		    f < a->doc->anims[i].first + a->doc->anims[i].n)
			return i;
	return -1;
}

int app_preview_frame(const struct app *a) {
	int ai = app_anim(a);

	if (ai < 0 || !a->playing)
		return a->ed.frame;
	return doc_anim_at(a->doc, ai, a->now - a->start);
}

static int app_settle(struct app *a, int rc) {
	ed_settle(&a->ed, rc);
	if (a->lo >= a->doc->npal || a->hi >= a->doc->npal)
		a->lo = a->hi = a->ed.color[0];
	if (a->ed.ramp >= a->doc->nramps)
		a->ed.ramp = a->doc->nramps - 1;
	return rc;
}

static int app_request(struct app *a, int req) {
	a->req = req;
	return 0;
}

static int app_field_int(const struct field *f, int lo, int hi, int *v) {
	char *end;
	long x = strtol(f->s, &end, 10);

	if (!f->len || *end || x < lo || x > hi)
		return -2;
	*v = (int)x;
	return 0;
}

static void app_field_set(struct field *f, const char *s, int numeric) {
	snprintf(f->s, sizeof(f->s), "%s", s);
	f->len = (int)strlen(f->s);
	f->numeric = numeric;
}

static void app_unique(const struct doc *d, const char *stem, char *out,
                       size_t n) {
	for (int k = 1;; k++) {
		int taken = 0;

		snprintf(out, n, "%s%d", stem, k);
		for (int i = 0; i < d->nanims; i++)
			taken |= !strcmp(d->anims[i].name, out);
		if (!taken)
			return;
	}
}

static void app_export_fields(struct app *a) {
	a->nfields = a->exp_kind == EXPORT_TOA                    ? 0
	             : a->exp_kind == EXPORT_SHEET && !a->exp_all ? 2
	                                                          : 1;
	if (a->focus >= a->nfields)
		a->focus = 0;
}

static void app_template_fields(struct app *a, const char *name, int w, int h) {
	char ws[16], hs[16];

	snprintf(ws, sizeof(ws), "%d", w);
	snprintf(hs, sizeof(hs), "%d", h);
	app_field_set(&a->field[0], name, 0);
	app_field_set(&a->field[1], ws, 1);
	app_field_set(&a->field[2], hs, 1);
	a->nfields = 3;
}

int app_dialog(struct app *a, int dlg, int target) {
	struct doc *d = a->doc;
	char num[16], name[DOC_LABEL + 1];
	int w, h;

	if (dlg == DLG_TEMPLATE && a->dlg == DLG_NEW) {
		a->keep[0] = a->field[0];
		a->keep[1] = a->field[1];
	}
	a->back = a->dlg == DLG_SETTINGS && dlg != DLG_SETTINGS ? DLG_SETTINGS
	          : a->dlg == DLG_NEW && dlg == DLG_TEMPLATE    ? DLG_NEW
	                                                        : DLG_NONE;
	a->dlg = dlg;
	a->target = target;
	a->focus = 0;
	a->nfields = 0;
	a->menu = -1;
	a->popup = 0;
	a->capture = -1;
	memset(a->field, 0, sizeof(a->field));
	switch (dlg) {
	case DLG_NEW:
		snprintf(num, sizeof(num), "%d", d->w);
		app_field_set(&a->field[0], num, 1);
		snprintf(num, sizeof(num), "%d", d->h);
		app_field_set(&a->field[1], num, 1);
		a->nfields = 2;
		a->page = a->set.ntmpl ? TEMPLATE_MINE : TEMPLATE_TUNDRA;
		a->tpick = -1;
		a->dscroll = 0;
		break;
	case DLG_TEMPLATE:
		if (target >= 0 && target < a->set.ntmpl) {
			app_template_fields(a, a->set.tmpl[target].name,
			                    a->set.tmpl[target].w, a->set.tmpl[target].h);
			break;
		}
		a->target = -1;
		if (a->back == DLG_NEW &&
		    app_field_int(&a->keep[0], 1, TTOA_SIZE_MAX, &w) == 0 &&
		    app_field_int(&a->keep[1], 1, TTOA_SIZE_MAX, &h) == 0) {
			const char *args[] = {a->keep[0].s, a->keep[1].s};

			text_fill(name, sizeof(name),
			          text_get(&a->text, TEXT_TEMPLATE_SIZE), args, 2);
			app_template_fields(a, name, w, h);
		} else {
			app_template_fields(a, "", d->w, d->h);
		}
		break;
	case DLG_RENAME:
		if (target == RENAME_LAYER)
			app_field_set(&a->field[0], d->layers[a->ed.layer].name, 0);
		else if (target == RENAME_ANIM)
			app_field_set(&a->field[0], d->anims[app_anim(a)].name, 0);
		else if (target == RENAME_RAMP)
			app_field_set(&a->field[0], d->ramps[a->ed.ramp].name, 0);
		else
			app_field_set(&a->field[0], a->set.w[a->set.ws].name, 0);
		a->nfields = 1;
		break;
	case DLG_TIME:
		snprintf(num, sizeof(num), "%d", d->frames[a->ed.frame].duration);
		app_field_set(&a->field[0], num, 1);
		a->nfields = 1;
		break;
	case DLG_CYCLE:
		app_field_set(&a->field[0], "100", 1);
		app_unique(d, "cycle", name, sizeof(name));
		app_field_set(&a->field[1], name, 0);
		a->nfields = 2;
		a->dir = 1;
		a->ramp = a->ed.ramp < 0 ? 0 : a->ed.ramp;
		break;
	case DLG_IMPORT:
		snprintf(num, sizeof(num), "%d", a->img->w);
		app_field_set(&a->field[0], num, 1);
		snprintf(num, sizeof(num), "%d", a->img->h);
		app_field_set(&a->field[1], num, 1);
		a->nfields = 2;
		break;
	case DLG_EXPORT:
		snprintf(num, sizeof(num), "%d", a->exp_scale);
		app_field_set(&a->field[0], num, 1);
		snprintf(num, sizeof(num), "%d",
		         app_anim(a) < 0 ? 1 : d->anims[app_anim(a)].n);
		app_field_set(&a->field[1], num, 1);
		app_export_fields(a);
		break;
	case DLG_SETTINGS:
		if (a->back != DLG_SETTINGS)
			a->page = PAGE_GENERAL;
		break;
	default:
		break;
	}
	return 0;
}

static void app_close(struct app *a) {
	int back = a->back;

	if (a->dlg == DLG_IMPORT)
		app_drop_import(a);
	if (a->dlg == DLG_SETTINGS)
		a->req = REQ_SETTINGS;
	a->dlg = DLG_NONE;
	a->capture = -1;
	if (back == DLG_SETTINGS) {
		a->dlg = DLG_SETTINGS;
		a->back = DLG_NONE;
	} else if (back == DLG_NEW) {
		a->dlg = DLG_NEW;
		a->back = DLG_NONE;
		a->field[0] = a->keep[0];
		a->field[1] = a->keep[1];
		a->nfields = 2;
		a->focus = 0;
	}
}

static int app_guard(struct app *a, int act) {
	if (!app_modified(a) || a->forced)
		return 0;
	app_dialog(a, DLG_DISCARD, 0);
	a->pending = act;
	return 1;
}

static int app_fail(struct app *a, int rc, int text) {
	if (rc == -1)
		app_say(a, TEXT_ERR_MEMORY, NULL, NULL);
	else if (rc < 0 && text >= 0)
		app_say(a, text, NULL, NULL);
	return rc;
}

static int app_imported(struct app *a, struct doc *d, const char *from) {
	char target[APP_PATH];

	snprintf(target, sizeof(target), "%s", a->dialogs ? "" : a->path);
	app_open(a, d, target);
	snprintf(a->from, sizeof(a->from), "%s", from);
	a->saved = doc_version(d) + 1;
	return 0;
}

static int app_import(struct app *a) {
	char from[APP_PATH], layer[DOC_LABEL + 1], anim[TTOA_NAME_MAX + 1];
	const char *one[] = {"1"};
	struct doc *d;
	int w, h, why, rc;

	if (app_field_int(&a->field[0], 1, TTOA_SIZE_MAX, &w) < 0 ||
	    app_field_int(&a->field[1], 1, TTOA_SIZE_MAX, &h) < 0)
		return app_fail(a, -2, TEXT_ERR_CELL);
	text_fill(layer, sizeof(layer), text_get(&a->text, TEXT_LAYERS_LAYER), one,
	          1);
	import_name(a->img_from, anim, sizeof(anim));
	rc = import_image(a->img, w, h, layer, anim, &d, &why);
	if (rc < 0)
		return app_fail(a, rc,
		                why == IMPORT_COLORS ? TEXT_ERR_COLORS : TEXT_ERR_CELL);
	snprintf(from, sizeof(from), "%s", a->img_from);
	app_close(a);
	return app_imported(a, d, from);
}

static int app_ok(struct app *a) {
	struct doc *d = a->doc;
	struct ed *e = &a->ed;
	int w, h, rc = 0, ai = app_anim(a);

	switch (a->dlg) {
	case DLG_NEW:
		if (app_field_int(&a->field[0], 1, TTOA_SIZE_MAX, &w) < 0 ||
		    app_field_int(&a->field[1], 1, TTOA_SIZE_MAX, &h) < 0)
			return app_fail(a, -2, TEXT_ERR_SIZE);
		app_close(a);
		return app_fail(a, app_new_doc(a, w, h), -1);
	case DLG_RENAME:
		if (a->target == RENAME_LAYER) {
			rc = doc_layer_name(d, e->layer, a->field[0].s);
			if (rc < 0)
				return app_fail(a, rc, TEXT_ERR_LABEL);
		} else if (a->target == RENAME_ANIM) {
			if (!doc_name_ok(a->field[0].s))
				return app_fail(a, -2, TEXT_ERR_NAME);
			rc = doc_anim_set(d, ai, a->field[0].s, d->anims[ai].loop);
			if (rc < 0)
				return app_fail(a, rc, TEXT_ERR_TAKEN);
		} else if (a->target == RENAME_RAMP) {
			struct doc_ramp r = d->ramps[e->ramp];

			if (!doc_label_ok(a->field[0].s))
				return app_fail(a, -2, TEXT_ERR_LABEL);
			snprintf(r.name, sizeof(r.name), "%s", a->field[0].s);
			if ((rc = doc_ramp_set(d, e->ramp, &r)) < 0)
				return app_fail(a, rc, TEXT_ERR_LABEL);
		} else {
			if (settings_ws_name(&a->set, a->set.ws, a->field[0].s) < 0)
				return app_fail(a, -2, TEXT_ERR_LABEL);
			a->req = REQ_SETTINGS;
		}
		break;
	case DLG_TIME:
		if (app_field_int(&a->field[0], 1, UINT16_MAX, &w) < 0)
			return app_fail(a, -2, TEXT_ERR_MS);
		if ((rc = doc_frames_ms(d, e->frame, 1, w)) < 0)
			return app_fail(a, rc, TEXT_ERR_MS);
		break;
	case DLG_CYCLE:
		if (app_field_int(&a->field[0], 1, UINT16_MAX, &w) < 0)
			return app_fail(a, -2, TEXT_ERR_MS);
		if (!doc_name_ok(a->field[1].s))
			return app_fail(a, -2, TEXT_ERR_NAME);
		rc = ed_cycle(e, a->ramp, a->dir, w, a->field[1].s);
		if (rc < 0)
			return app_fail(a, rc, TEXT_ERR_TAKEN);
		e->frame = d->anims[rc].first;
		rc = 0;
		break;
	case DLG_EXPORT:
		if (a->nfields > 0 &&
		    app_field_int(&a->field[0], 1, EXPORT_SCALE_MAX, &w) < 0)
			return app_fail(a, -2, TEXT_ERR_SCALE);
		if (a->nfields > 1 &&
		    app_field_int(&a->field[1], 1, UINT16_MAX, &h) < 0)
			return app_fail(a, -2, TEXT_ERR_COLUMNS);
		if (a->nfields > 0)
			a->exp_scale = w;
		a->exp_cols = a->nfields > 1 ? h : 0;
		app_close(a);
		return app_request(a, REQ_EXPORT);
	case DLG_IMPORT:
		return app_import(a);
	case DLG_TEMPLATE:
		if (!doc_label_ok(a->field[0].s))
			return app_fail(a, -2, TEXT_ERR_LABEL);
		if (app_field_int(&a->field[1], 1, TTOA_SIZE_MAX, &w) < 0 ||
		    app_field_int(&a->field[2], 1, TTOA_SIZE_MAX, &h) < 0)
			return app_fail(a, -2, TEXT_ERR_SIZE);
		if (a->target >= 0)
			rc = settings_tmpl_set(&a->set, a->target, a->field[0].s, w, h);
		else if ((rc = settings_tmpl_add(&a->set, a->field[0].s, w, h)) < 0)
			return app_fail(a, rc, TEXT_ERR_FULL);
		a->tsel = a->target >= 0 ? a->target : rc;
		a->req = REQ_SETTINGS;
		if (a->back == DLG_NEW) {
			app_field_set(&a->keep[0], a->field[1].s, 1);
			app_field_set(&a->keep[1], a->field[2].s, 1);
			a->page = TEMPLATE_MINE;
			a->tpick = -1;
		}
		app_close(a);
		return 0;
	case DLG_DISCARD:
		app_close(a);
		a->forced = 1;
		rc = app_act(a, a->pending, 1);
		a->forced = 0;
		return rc;
	default:
		break;
	}
	app_close(a);
	return app_settle(a, rc);
}

static void app_set_lang(struct app *a, int lang) {
	struct text t;

	if (lang == a->set.lang || text_load(&t, lang) < 0)
		return;
	text_free(&a->text);
	a->text = t;
	a->set.lang = lang;
}

static int app_ws_switch(struct app *a, int ws) {
	if (ws < 0 || ws >= a->set.nws)
		return -2;
	a->set.ws = ws;
	a->req = REQ_SETTINGS;
	if (a->cols)
		app_resize(a, a->cols, a->rows, a->cw, a->ch);
	return 0;
}

int app_cmd(struct app *a, int cmd) {
	char name[DOC_LABEL + 1], num[16];
	const char *arg[] = {num};
	int rc, clash;

	switch (cmd) {
	case CMD_OK:
		return a->dlg == DLG_DISCARD ? -2 : app_ok(a);
	case CMD_CANCEL:
		app_close(a);
		return 0;
	case CMD_DISCARD:
		return a->dlg == DLG_DISCARD ? app_ok(a) : -2;
	case CMD_WS_NEW:
	case CMD_WS_DUP:
		snprintf(num, sizeof(num), "%d", a->set.nws + 1);
		text_fill(name, sizeof(name), text_get(&a->text, TEXT_WS_WORKSPACE),
		          arg, 1);
		if ((rc = settings_ws_add(&a->set, a->set.ws, name)) < 0)
			return app_fail(a, rc, TEXT_ERR_FULL);
		if (cmd == CMD_WS_NEW)
			layout_draw(&a->set.w[rc].lay);
		return app_ws_switch(a, rc);
	case CMD_WS_RENAME:
		return app_dialog(a, DLG_RENAME, RENAME_WS);
	case CMD_WS_DEL:
		if (settings_ws_del(&a->set, a->set.ws) < 0)
			return app_fail(a, -2, TEXT_ERR_LAST);
		return app_ws_switch(a, a->set.ws);
	case CMD_WS_EDIT:
		app_close(a);
		a->edit = 1;
		return 0;
	case CMD_KEYS_RESET:
		keys_default(&a->set.keys);
		a->req = REQ_SETTINGS;
		return 0;
	case CMD_KEYS_NONE:
		if (a->capture < 0)
			return -2;
		keys_set(&a->set.keys, a->capture, NULL, 0, &clash);
		a->capture = -1;
		a->req = REQ_SETTINGS;
		return 0;
	case CMD_TEMPLATE_SAVE:
		return a->dlg == DLG_NEW ? app_dialog(a, DLG_TEMPLATE, -1) : -2;
	case CMD_TEMPLATE_NEW:
		return app_dialog(a, DLG_TEMPLATE, -1);
	case CMD_TEMPLATE_EDIT:
		if (a->tsel < 0 || a->tsel >= a->set.ntmpl)
			return -2;
		return app_dialog(a, DLG_TEMPLATE, a->tsel);
	case CMD_TEMPLATE_DEL:
		if (settings_tmpl_del(&a->set, a->tsel) < 0)
			return -2;
		if (a->tsel >= a->set.ntmpl)
			a->tsel = a->set.ntmpl - 1;
		a->req = REQ_SETTINGS;
		return 0;
	}
	return -2;
}

int app_templates(const struct app *a, int group) {
	return group == TEMPLATE_MINE     ? a->set.ntmpl
	       : group == TEMPLATE_TUNDRA ? templates_ntundra
	       : group == TEMPLATE_COMMON ? templates_ncommon
	                                  : 0;
}

int app_template_size(const struct app *a, int group, int i, int *w, int *h) {
	if (i < 0 || i >= app_templates(a, group))
		return -2;
	if (group == TEMPLATE_MINE) {
		*w = a->set.tmpl[i].w;
		*h = a->set.tmpl[i].h;
	} else if (group == TEMPLATE_TUNDRA) {
		templates_scaled(&templates_tundra[i], a->set.tmpl_scale, w, h);
	} else {
		*w = templates_common[i][0];
		*h = templates_common[i][1];
	}
	return 0;
}

int app_template(struct app *a, int group, int i) {
	char num[16];
	int w, h;

	if (a->dlg != DLG_NEW || app_template_size(a, group, i, &w, &h) < 0)
		return -2;
	snprintf(num, sizeof(num), "%d", w);
	app_field_set(&a->field[0], num, 1);
	snprintf(num, sizeof(num), "%d", h);
	app_field_set(&a->field[1], num, 1);
	a->tpick = group == TEMPLATE_TUNDRA ? i : -1;
	return 0;
}

int app_can(const struct app *a, int act) {
	const struct doc *d = a->doc;
	const struct ed *e = &a->ed;
	int ai, k, n;

	if (act < 0 || act >= ACT_COUNT || !d)
		return 0;
	if (a->edit)
		return act == ACT_LAYOUT_DONE;
	if (act == ACT_LAYOUT_DONE)
		return 0;
	if (a->dlg != DLG_NONE)
		return 0;
	if (e->down && act != ACT_PEN_UP &&
	    !(a->pen && act >= ACT_LEFT && act <= ACT_RIGHT))
		return 0;
	ai = app_anim(a);
	n = ai < 0 ? 0 : d->anims[ai].n;
	k = ai < 0 ? 0 : e->frame - d->anims[ai].first;
	switch (act) {
	case ACT_UNDO:
		return d->hist.pos > 0;
	case ACT_REDO:
		return d->hist.pos < d->hist.n;
	case ACT_CUT:
	case ACT_CLEAR:
		return d->sel.on && doc_editable(d, e->layer);
	case ACT_COPY:
	case ACT_SELECT_NONE:
		return d->sel.on;
	case ACT_FLIP_H:
	case ACT_FLIP_V:
	case ACT_ROTATE_CW:
	case ACT_ROTATE_CCW:
		return d->sel.on && doc_editable(d, e->layer);
	case ACT_PASTE:
	case ACT_PUT:
		return e->clip.px && doc_editable(d, e->layer);
	case ACT_OPEN:
	case ACT_SAVE_AS:
	case ACT_THEME_VIEW:
		return a->dialogs;
	case ACT_REF_ADD:
		return a->dialogs && d->nrefs < TTOAP_REFS_MAX;
	case ACT_REF_DEL:
	case ACT_REF_FIT:
	case ACT_REF_PICK:
	case ACT_TRACE:
		return d->nrefs > 0;
	case ACT_REF_PREV:
	case ACT_REF_NEXT:
		return d->nrefs > 1;
	case ACT_THEME_BACK:
		return a->other != NULL;
	case ACT_LAYER_DEL:
		return d->nlayers > 1;
	case ACT_LAYER_MERGE:
		return e->layer + 1 < d->nlayers && doc_editable(d, e->layer + 1);
	case ACT_LAYER_UP:
		return e->layer > 0;
	case ACT_LAYER_DOWN:
		return e->layer + 1 < d->nlayers;
	case ACT_LAYER_NEW:
	case ACT_LAYER_DUP:
		return d->nlayers < TTOAP_LAYERS_MAX;
	case ACT_ANIM_NEW:
		return d->nanims < TTOA_ANIMS_MAX && d->nframes < TTOA_FRAMES_MAX;
	case ACT_ANIM_DUP:
		return ai >= 0 && d->nanims < TTOA_ANIMS_MAX &&
		       d->nframes + n <= TTOA_FRAMES_MAX;
	case ACT_ANIM_DEL:
	case ACT_ANIM_RENAME:
	case ACT_ANIM_LOOP:
	case ACT_FRAME_TIME:
	case ACT_FRAME_PREV:
	case ACT_FRAME_NEXT:
	case ACT_PLAY:
		return ai >= 0;
	case ACT_ANIM_UP:
		return ai > 0;
	case ACT_ANIM_DOWN:
		return ai >= 0 && ai + 1 < d->nanims;
	case ACT_FRAME_NEW:
	case ACT_FRAME_DUP:
		return ai >= 0 && d->nframes < TTOA_FRAMES_MAX;
	case ACT_FRAME_DEL:
		return n > 1;
	case ACT_FRAME_LEFT:
		return ai >= 0 && k > 0;
	case ACT_FRAME_RIGHT:
		return ai >= 0 && k + 1 < n;
	case ACT_CYCLE:
		return d->nramps > 0 && d->nanims < TTOA_ANIMS_MAX;
	case ACT_COLOR_ADD:
		return d->npal < TTOAP_PALETTE_MAX;
	case ACT_RAMP_NEW:
		return a->hi > a->lo && a->lo > 0 && d->nramps < TTOAP_RAMPS_MAX;
	case ACT_RAMP_DEL:
	case ACT_RAMP_RENAME:
		return e->ramp >= 0 && e->ramp < d->nramps;
	case ACT_PAINT:
	case ACT_ERASE:
		return doc_editable(d, e->layer);
	default:
		return 1;
	}
}

static int app_under(struct app *a, int act) {
	struct doc_color pal[TTOAP_PALETTE_MAX];

	a->set.under = act == ACT_UNDER_TUNDRA  ? UNDER_TUNDRA
	               : act == ACT_UNDER_COLOR ? UNDER_COLOR
	                                        : UNDER_CHECKER;
	if (act == ACT_UNDER_COLOR) {
		doc_frame_palette(a->doc, a->frame_colors ? a->ed.frame : 0, pal);
		a->set.under_argb =
		    0xff000000u |
		    theme_resolve(a->other ? a->other : a->theme, &pal[a->ed.color[0]]);
	}
	a->req = REQ_SETTINGS;
	return 0;
}

int app_look(const struct app *a) {
	if (a->drag == DRAG_STROKE)
		return LOOK_CROSS;
	if (a->drag == DRAG_PAN)
		return LOOK_MOVE;
	for (int i = 0; a->drag == DRAG_NONE && i < a->nit; i++)
		if (a->it[i].kind == IT_CANVAS && a->it[i].flags & IT_HOT)
			return LOOK_CROSS;
	return LOOK_ARROW;
}

int app_on(const struct app *a, int act) {
	const struct doc *d = a->doc;
	const struct ed *e = &a->ed;
	int ai;

	if (!d)
		return 0;
	for (int t = 0; t < APP_NTOOLS; t++)
		if (app_tool_acts[t] == act)
			return (int)e->tool == t;
	ai = app_anim(a);
	switch (act) {
	case ACT_GRID:
		return a->set.grid;
	case ACT_UNDER_CHECKER:
		return a->set.under == UNDER_CHECKER;
	case ACT_UNDER_TUNDRA:
		return a->set.under == UNDER_TUNDRA;
	case ACT_UNDER_COLOR:
		return a->set.under == UNDER_COLOR;
	case ACT_TILE_MODE:
		return e->tilemode;
	case ACT_PIXEL_PERFECT:
		return e->pixel_perfect;
	case ACT_SYM_X:
		return (e->sym & SYM_X) != 0;
	case ACT_SYM_Y:
		return (e->sym & SYM_Y) != 0;
	case ACT_FILLED:
		return e->filled;
	case ACT_ANIM_LOOP:
		return ai >= 0 && d->anims[ai].loop;
	case ACT_FRAME_COLORS:
		return a->frame_colors;
	case ACT_PLAY:
		return a->playing;
	case ACT_REF_PICK:
		return a->ref_pick;
	case ACT_TRACE:
		return app_traced(a) && app_ref_path(a) &&
		       !strcmp(app_traced(a), app_ref_path(a));
	case ACT_LAYER_HIDE:
		return (d->layers[e->layer].flags & DOC_HIDDEN) != 0;
	case ACT_LAYER_LOCK:
		return (d->layers[e->layer].flags & DOC_LOCKED) != 0;
	case ACT_THEME_VIEW:
		return a->other != NULL;
	default:
		return 0;
	}
}

static struct ev app_ev(const struct app *a, int kind) {
	struct ev ev;

	memset(&ev, 0, sizeof(ev));
	ev.kind = kind;
	ev.x = a->cx;
	ev.y = a->cy;
	return ev;
}

static void app_show_cursor(struct app *a) {
	struct rect c = a->place.canvas;
	int x = a->ox + a->cx * a->zoom, y = a->oy + a->cy * a->zoom;
	int w = c.w * a->cw, h = c.h * a->ch;

	a->cursor = 1;
	if (x < 0 || x + a->zoom > w)
		a->ox = w / 2 - a->cx * a->zoom;
	if (y < 0 || y + a->zoom > h)
		a->oy = h / 2 - a->cy * a->zoom;
	if (x < 0 || x + a->zoom > w || y < 0 || y + a->zoom > h)
		a->fit = 0;
}

static int app_cursor(struct app *a, int dx, int dy, int count) {
	struct ed *e = &a->ed;
	int rc = 0;

	for (int i = 0; i < count; i++) {
		int x = a->cx + dx, y = a->cy + dy;
		struct ev ev;

		if (x < 0 || y < 0 || x >= a->doc->w || y >= a->doc->h)
			break;
		a->cx = x;
		a->cy = y;
		if (a->pen && e->down) {
			ev = app_ev(a, EV_MOVE);
			if ((rc = ed_event(e, &ev)) < 0)
				break;
		}
	}
	app_show_cursor(a);
	return rc;
}

struct rect app_visual(const struct app *a) {
	int x0 = a->vx < a->cx ? a->vx : a->cx, y0 = a->vy < a->cy ? a->vy : a->cy;
	int x1 = a->vx < a->cx ? a->cx : a->vx, y1 = a->vy < a->cy ? a->cy : a->vy;

	return (struct rect){x0, y0, x1 - x0 + 1, y1 - y0 + 1};
}

static int app_frame_step(struct app *a, int dir, int count) {
	int ai = app_anim(a), n, k;

	if (ai < 0)
		return -2;
	n = a->doc->anims[ai].n;
	k = a->ed.frame - a->doc->anims[ai].first;
	k = ((k + dir * count) % n + n) % n;
	return ed_frame(&a->ed, a->doc->anims[ai].first + k);
}

static int app_layer_act(struct app *a, int act) {
	struct doc *d = a->doc;
	struct ed *e = &a->ed;
	char name[DOC_LABEL + 1], num[16];
	const char *arg[] = {num};
	int l = e->layer, rc;

	switch (act) {
	case ACT_LAYER_NEW:
		snprintf(num, sizeof(num), "%d", d->nlayers + 1);
		text_fill(name, sizeof(name), text_get(&a->text, TEXT_LAYERS_LAYER),
		          arg, 1);
		if ((rc = doc_layer_add(d, l, name)) >= 0)
			e->layer = l;
		return rc;
	case ACT_LAYER_DUP:
		return doc_layer_dup(d, l, d->layers[l].name);
	case ACT_LAYER_DEL:
		return doc_layer_del(d, l);
	case ACT_LAYER_UP:
		if ((rc = doc_layer_move(d, l, l - 1)) >= 0)
			e->layer = l - 1;
		return rc;
	case ACT_LAYER_DOWN:
		if ((rc = doc_layer_move(d, l, l + 1)) >= 0)
			e->layer = l + 1;
		return rc;
	case ACT_LAYER_MERGE:
		return doc_layer_merge(d, l);
	case ACT_LAYER_HIDE:
		return doc_layer_flags(d, l, d->layers[l].flags ^ DOC_HIDDEN);
	case ACT_LAYER_LOCK:
		return doc_layer_flags(d, l, d->layers[l].flags ^ DOC_LOCKED);
	}
	return -2;
}

static int app_anim_act(struct app *a, int act) {
	struct doc *d = a->doc;
	struct ed *e = &a->ed;
	int ai = app_anim(a), k, rc;
	char name[TTOA_NAME_MAX + 1];

	k = ai < 0 ? 0 : e->frame - d->anims[ai].first;
	switch (act) {
	case ACT_ANIM_NEW:
		app_unique(d, "anim", name, sizeof(name));
		if ((rc = doc_anim_add(d, ai + 1, name)) >= 0)
			e->frame = d->anims[rc].first;
		return rc;
	case ACT_ANIM_DUP:
		app_unique(d, "anim", name, sizeof(name));
		if ((rc = doc_anim_dup(d, ai, name)) >= 0)
			e->frame = d->anims[rc].first + k;
		return rc;
	case ACT_ANIM_DEL:
		if ((rc = doc_anim_del(d, ai)) < 0)
			return rc;
		e->frame = !d->nanims       ? 0
		           : ai < d->nanims ? d->anims[ai].first
		                            : d->anims[d->nanims - 1].first;
		return rc;
	case ACT_ANIM_UP:
	case ACT_ANIM_DOWN:
		rc = doc_anim_move(d, ai, act == ACT_ANIM_UP ? ai - 1 : ai + 1);
		if (rc >= 0)
			e->frame = d->anims[act == ACT_ANIM_UP ? ai - 1 : ai + 1].first + k;
		return rc;
	case ACT_ANIM_LOOP:
		return doc_anim_set(d, ai, d->anims[ai].name, !d->anims[ai].loop);
	case ACT_FRAME_NEW:
	case ACT_FRAME_DUP:
		rc = doc_frames_copy(d, act == ACT_FRAME_NEW ? 0 : e->frame, 1, ai,
		                     k + 1);
		if (rc >= 0)
			e->frame = d->anims[ai].first + k + 1;
		return rc;
	case ACT_FRAME_DEL:
		if ((rc = doc_frames_del(d, ai, k, 1)) >= 0 && k == d->anims[ai].n)
			e->frame--;
		return rc;
	case ACT_FRAME_LEFT:
	case ACT_FRAME_RIGHT:
		rc = doc_frame_move(d, ai, k, act == ACT_FRAME_LEFT ? k - 1 : k + 1);
		if (rc >= 0)
			e->frame += act == ACT_FRAME_LEFT ? -1 : 1;
		return rc;
	}
	return -2;
}

static int app_ramp_new(struct app *a) {
	struct doc *d = a->doc;
	struct doc_ramp r;
	char num[16];
	const char *arg[] = {num};
	int rc;

	memset(&r, 0, sizeof(r));
	snprintf(num, sizeof(num), "%d", d->nramps + 1);
	text_fill(r.name, sizeof(r.name), text_get(&a->text, TEXT_PALETTE_RAMP),
	          arg, 1);
	r.n = a->hi - a->lo + 1;
	for (int i = 0; i < r.n; i++)
		r.entries[i] = (uint8_t)(a->lo + i);
	if ((rc = doc_ramp_set(d, d->nramps, &r)) >= 0)
		a->ed.ramp = d->nramps - 1;
	return rc;
}

static int app_run(struct app *a, int act, int count) {
	struct doc *d = a->doc;
	struct ed *e = &a->ed;
	int rc = 0, ai;

	if (!app_can(a, act)) {
		if (!a->dialogs && a->dlg == DLG_NONE && !a->edit &&
		    (act == ACT_OPEN || act == ACT_SAVE_AS || act == ACT_THEME_VIEW))
			app_say(a, TEXT_ERR_NO_DIALOG, NULL, NULL);
		return -2;
	}
	if (count < 1)
		count = 1;
	a->msg = 0;
	ai = app_anim(a);
	for (int t = 0; t < APP_NTOOLS; t++)
		if (app_tool_acts[t] == act) {
			a->group_tool[app_tool_group(t)] = t;
			return ed_tool(e, (enum tool)t);
		}
	switch (act) {
	case ACT_NEW:
		return app_guard(a, act) ? 0 : app_dialog(a, DLG_NEW, 0);
	case ACT_OPEN:
		return app_guard(a, act) ? 0 : app_request(a, REQ_OPEN);
	case ACT_SAVE:
		if (!a->path[0] && !a->dialogs)
			return app_fail(a, -2, TEXT_ERR_NO_DIALOG);
		return app_request(a, a->path[0] ? REQ_SAVE : REQ_SAVE_AS);
	case ACT_SAVE_AS:
		return app_request(a, REQ_SAVE_AS);
	case ACT_EXPORT:
		return app_dialog(a, DLG_EXPORT, 0);
	case ACT_REF_ADD:
		if (!a->dialogs)
			return app_fail(a, -2, TEXT_ERR_NO_DIALOG);
		return app_request(a, REQ_REF_ADD);
	case ACT_REF_DEL:
		if ((rc = doc_ref_del(d, a->ref)) < 0)
			return app_fail(a, rc, -1);
		a->ref = a->ref >= d->nrefs && a->ref > 0 ? d->nrefs - 1 : a->ref;
		a->ref_zoom = 0;
		return 0;
	case ACT_REF_PREV:
	case ACT_REF_NEXT:
		if (d->nrefs > 0)
			a->ref =
			    (a->ref + (act == ACT_REF_NEXT ? 1 : d->nrefs - 1)) % d->nrefs;
		a->ref_zoom = 0;
		return 0;
	case ACT_REF_FIT:
		a->ref_zoom = 0;
		return 0;
	case ACT_REF_PICK:
		a->ref_pick = !a->ref_pick;
		return 0;
	case ACT_TRACE:
		if (app_on(a, ACT_TRACE))
			a->trace[0] = 0;
		else if (app_ref_path(a))
			snprintf(a->trace, sizeof(a->trace), "%s", app_ref_path(a));
		return 0;
	case ACT_QUIT:
		return app_guard(a, act) ? 0 : app_request(a, REQ_QUIT);
	case ACT_UNDO:
	case ACT_REDO:
		for (int i = 0; i < count && rc >= 0; i++)
			rc = act == ACT_UNDO ? ed_undo(e) : ed_redo(e);
		return app_settle(a, rc);
	case ACT_CUT:
		return app_settle(a, app_fail(a, ed_cut(e), -1));
	case ACT_COPY:
		return app_fail(a, ed_copy(e), -1);
	case ACT_PASTE: {
		int x, y;

		app_doc_at(a, a->place.canvas.x * a->cw, a->place.canvas.y * a->ch, &x,
		           &y);
		x = x < 0 ? 0 : x >= d->w ? 0 : x;
		y = y < 0 ? 0 : y >= d->h ? 0 : y;
		return app_fail(a, ed_paste(e, x, y), TEXT_ERR_LOCKED);
	}
	case ACT_PUT:
		return app_fail(a, ed_paste(e, a->cx, a->cy), TEXT_ERR_LOCKED);
	case ACT_CLEAR:
		return app_fail(a, ed_clear(e), -1);
	case ACT_SELECT_ALL:
		return app_fail(a, ed_select_all(e), -1);
	case ACT_SELECT_NONE:
		return app_fail(a, ed_select_none(e), -1);
	case ACT_FLIP_H:
	case ACT_FLIP_V:
		return app_fail(a, ed_flip(e, act == ACT_FLIP_V), -1);
	case ACT_ROTATE_CW:
	case ACT_ROTATE_CCW:
		return app_fail(a, ed_rotate(e, act == ACT_ROTATE_CW), -1);
	case ACT_SETTINGS:
		return app_dialog(a, DLG_SETTINGS, 0);
	case ACT_ZOOM_IN:
	case ACT_ZOOM_OUT: {
		int z = a->zoom;
		int cx = (a->place.canvas.x + a->place.canvas.w / 2) * a->cw;
		int cy = (a->place.canvas.y + a->place.canvas.h / 2) * a->ch;

		for (int i = 0; i < count && z <= APP_ZOOM_MAX; i++)
			z = act == ACT_ZOOM_IN ? z * 2 : z / 2;
		app_zoom(a, z, cx, cy);
		return 0;
	}
	case ACT_ZOOM_FIT:
		a->fit = 1;
		app_fit(a);
		return 0;
	case ACT_ZOOM_ONE:
		app_zoom(a, 1, (a->place.canvas.x + a->place.canvas.w / 2) * a->cw,
		         (a->place.canvas.y + a->place.canvas.h / 2) * a->ch);
		return 0;
	case ACT_GRID:
		a->set.grid = !a->set.grid;
		a->req = REQ_SETTINGS;
		return 0;
	case ACT_UNDER_CHECKER:
	case ACT_UNDER_TUNDRA:
	case ACT_UNDER_COLOR:
		return app_under(a, act);
	case ACT_TILE_MODE:
		e->tilemode = !e->tilemode;
		return 0;
	case ACT_THEME_VIEW:
		return app_request(a, REQ_THEME);
	case ACT_THEME_BACK:
		app_view_theme(a, NULL);
		return 0;
	case ACT_LAYER_NEW:
	case ACT_LAYER_DUP:
	case ACT_LAYER_DEL:
	case ACT_LAYER_UP:
	case ACT_LAYER_DOWN:
	case ACT_LAYER_MERGE:
	case ACT_LAYER_HIDE:
	case ACT_LAYER_LOCK:
		if ((rc = ed_ready(e)) < 0)
			return rc;
		return app_settle(a, app_fail(a, app_layer_act(a, act), -1));
	case ACT_LAYER_RENAME:
		return app_dialog(a, DLG_RENAME, RENAME_LAYER);
	case ACT_ANIM_NEW:
	case ACT_ANIM_DUP:
	case ACT_ANIM_DEL:
	case ACT_ANIM_UP:
	case ACT_ANIM_DOWN:
	case ACT_ANIM_LOOP:
	case ACT_FRAME_NEW:
	case ACT_FRAME_DUP:
	case ACT_FRAME_DEL:
	case ACT_FRAME_LEFT:
	case ACT_FRAME_RIGHT:
		if ((rc = ed_ready(e)) < 0)
			return rc;
		return app_settle(a, app_fail(a, app_anim_act(a, act), -1));
	case ACT_ANIM_RENAME:
		return app_dialog(a, DLG_RENAME, RENAME_ANIM);
	case ACT_FRAME_TIME:
		return app_dialog(a, DLG_TIME, 0);
	case ACT_FRAME_PREV:
	case ACT_FRAME_NEXT:
		return app_frame_step(a, act == ACT_FRAME_PREV ? -1 : 1, count);
	case ACT_PLAY:
		a->playing = !a->playing;
		a->start = a->now;
		return 0;
	case ACT_FRAME_COLORS:
		a->frame_colors = !a->frame_colors;
		return 0;
	case ACT_CYCLE:
		return app_dialog(a, DLG_CYCLE, 0);
	case ACT_KEYS:
		return app_dialog(a, DLG_KEYS, 0);
	case ACT_ABOUT:
		return app_dialog(a, DLG_ABOUT, 0);
	case ACT_SIZE_DOWN:
	case ACT_SIZE_UP:
		e->size += act == ACT_SIZE_UP ? count : -count;
		e->size = e->size < 1 ? 1 : e->size > BRUSH_MAX ? BRUSH_MAX : e->size;
		return 0;
	case ACT_SWAP_COLORS: {
		int c = e->color[0];

		e->color[0] = e->color[1];
		e->color[1] = c;
		a->lo = a->hi = e->color[0];
		return 0;
	}
	case ACT_PIXEL_PERFECT:
		e->pixel_perfect = !e->pixel_perfect;
		return 0;
	case ACT_SYM_X:
		e->sym ^= SYM_X;
		return 0;
	case ACT_SYM_Y:
		e->sym ^= SYM_Y;
		return 0;
	case ACT_FILLED:
		e->filled = !e->filled;
		return 0;
	case ACT_LEFT:
		return app_cursor(a, -1, 0, count);
	case ACT_DOWN:
		return app_cursor(a, 0, 1, count);
	case ACT_UP:
		return app_cursor(a, 0, -1, count);
	case ACT_RIGHT:
		return app_cursor(a, 1, 0, count);
	case ACT_PEN_DOWN: {
		struct ev ev = app_ev(a, EV_DOWN);

		if (a->pen)
			return 0;
		app_show_cursor(a);
		if ((rc = ed_event(e, &ev)) < 0)
			return rc;
		a->pen = 1;
		return 0;
	}
	case ACT_PEN_UP: {
		struct ev ev = app_ev(a, EV_UP);

		if (a->pen) {
			a->pen = 0;
			return e->down ? ed_event(e, &ev) : 0;
		}
		if (a->visual) {
			a->visual = 0;
			return app_fail(a, ed_select_rect(e, app_visual(a)), -1);
		}
		a->menu = -1;
		a->popup = 0;
		return 0;
	}
	case ACT_PAINT:
	case ACT_ERASE:
		app_show_cursor(a);
		return app_fail(
		    a, ed_pixel(e, a->cx, a->cy, act == ACT_PAINT ? e->color[0] : 0),
		    -1);
	case ACT_VISUAL:
		app_show_cursor(a);
		if (a->visual) {
			a->visual = 0;
			return app_fail(a, ed_select_rect(e, app_visual(a)), -1);
		}
		a->visual = 1;
		a->vx = a->cx;
		a->vy = a->cy;
		return 0;
	case ACT_COLOR_ADD: {
		struct doc_color c = d->pal[e->color[0]];

		if (!e->color[0])
			c = (struct doc_color){{TTOA_FIXED, 255, 0, 0, 0, 0, 0}, ""};
		if ((rc = doc_pal_add(d, &c)) < 0)
			return app_fail(a, rc, -1);
		e->color[0] = d->npal - 1;
		a->lo = a->hi = e->color[0];
		return 0;
	}
	case ACT_RAMP_NEW:
		return app_fail(a, app_ramp_new(a), -1);
	case ACT_RAMP_DEL:
		rc = doc_ramp_del(d, e->ramp);
		return app_settle(a, app_fail(a, rc, -1));
	case ACT_RAMP_RENAME:
		return app_dialog(a, DLG_RENAME, RENAME_RAMP);
	case ACT_LAYOUT_DONE:
		a->edit = 0;
		a->req = REQ_SETTINGS;
		return 0;
	}
	(void)ai;
	return -2;
}

int app_act(struct app *a, int act, int count) {
	int rc = app_run(a, act, count);

	return rc < 0 ? rc : 0;
}

static void app_prop_name(int prop, int *lo, int *hi) {
	switch (prop) {
	case PROP_SIZE:
		*lo = 1;
		*hi = BRUSH_MAX;
		return;
	case PROP_BRUSH:
		*lo = BRUSH_SQUARE;
		*hi = BRUSH_FLAT;
		return;
	case PROP_ANGLE:
		*lo = 0;
		*hi = 179;
		return;
	case PROP_PATTERN:
		*lo = 2;
		*hi = 4;
		return;
	case PROP_DENSITY:
		*lo = 0;
		*hi = 16;
		return;
	case PROP_RED:
	case PROP_GREEN:
	case PROP_BLUE:
	case PROP_ALPHA:
		*lo = 0;
		*hi = 255;
		return;
	case PROP_BUTTONS:
		*lo = BUTTONS_ICONS;
		*hi = BUTTONS_BOTH;
		return;
	case PROP_TEMPLATE_SCALE:
		*lo = 1;
		*hi = TEMPLATE_SCALE_MAX;
		return;
	case PROP_DIR:
		*lo = -1;
		*hi = 1;
		return;
	case PROP_EXPORT_KIND:
		*lo = 0;
		*hi = EXPORT_KINDS - 1;
		return;
	case PROP_TRACE:
		*lo = 0;
		*hi = 255;
		return;
	default:
		*lo = 0;
		*hi = 1;
		return;
	}
}

void app_prop_range(const struct app *a, int prop, int *lo, int *hi) {
	app_prop_name(prop, lo, hi);
	if (prop == PROP_RAMP) {
		*lo = -1;
		*hi = a->doc->nramps - 1;
	} else if (prop == PROP_LANG) {
		*lo = 0;
		*hi = text_nlangs - 1;
	}
}

static struct doc_color app_color(const struct app *a) {
	struct doc_color pal[TTOAP_PALETTE_MAX];

	doc_frame_palette(a->doc, a->frame_colors ? a->ed.frame : 0, pal);
	return pal[a->ed.color[0]];
}

int app_prop(const struct app *a, int prop) {
	const struct ed *e = &a->ed;
	struct doc_color c;

	switch (prop) {
	case PROP_SIZE:
		return e->size;
	case PROP_BRUSH:
		return (int)e->brush;
	case PROP_ANGLE:
		return e->angle;
	case PROP_PATTERN:
		return e->pattern;
	case PROP_DENSITY:
		return e->density;
	case PROP_RAMP:
		return e->ramp;
	case PROP_RED:
	case PROP_GREEN:
	case PROP_BLUE:
	case PROP_ALPHA:
		c = app_color(a);
		return prop == PROP_RED     ? c.c.r
		       : prop == PROP_GREEN ? c.c.g
		       : prop == PROP_BLUE  ? c.c.b
		                            : c.c.alpha;
	case PROP_LANG:
		return a->set.lang;
	case PROP_BUTTONS:
		return a->set.buttons;
	case PROP_PRESSURE_SIZE:
		return a->set.pressure_size;
	case PROP_PRESSURE_DENSITY:
		return a->set.pressure_density;
	case PROP_TILT:
		return a->set.tilt;
	case PROP_TEMPLATE_SCALE:
		return a->set.tmpl_scale;
	case PROP_DIR:
		return a->dir;
	case PROP_EXPORT_KIND:
		return a->exp_kind;
	case PROP_EXPORT_ALL:
		return a->exp_all;
	case PROP_TRACE:
		return a->trace_alpha;
	}
	return 0;
}

static int app_set_color(struct app *a, const struct doc_color *c) {
	int entry = a->ed.color[0];
	int rc;

	if (!entry || a->ed.down)
		return -2;
	if (a->frame_colors && a->ed.frame > 0)
		rc = doc_frame_color(a->doc, a->ed.frame, entry, c);
	else
		rc = doc_pal_set(a->doc, entry, c);
	return app_fail(a, rc, -1);
}

int app_pick_theme(struct app *a, int i) {
	struct doc_color c;
	const struct theme *t = a->theme;

	if (!t || i < 0 || i >= t->n)
		return -2;
	theme_pick(t, i, &c);
	return app_set_color(a, &c);
}

int app_set_prop(struct app *a, int prop, int v) {
	struct ed *e = &a->ed;
	struct doc_color c;
	int lo, hi;

	app_prop_range(a, prop, &lo, &hi);
	if (v < lo || v > hi || (prop == PROP_PATTERN && v == 3) ||
	    (prop == PROP_DIR && !v))
		return -2;
	switch (prop) {
	case PROP_SIZE:
		e->size = v;
		break;
	case PROP_BRUSH:
		e->brush = (enum brush)v;
		break;
	case PROP_ANGLE:
		e->angle = v;
		break;
	case PROP_PATTERN:
		e->pattern = v;
		break;
	case PROP_DENSITY:
		e->density = v;
		break;
	case PROP_RAMP:
		e->ramp = v;
		break;
	case PROP_RED:
	case PROP_GREEN:
	case PROP_BLUE:
	case PROP_ALPHA:
		c = app_color(a);
		if (c.c.kind != TTOA_FIXED && prop != PROP_ALPHA) {
			c.c.kind = TTOA_FIXED;
			c.c.ref = 0;
			memset(c.name, 0, sizeof(c.name));
		}
		if (prop == PROP_RED)
			c.c.r = (uint8_t)v;
		else if (prop == PROP_GREEN)
			c.c.g = (uint8_t)v;
		else if (prop == PROP_BLUE)
			c.c.b = (uint8_t)v;
		else
			c.c.alpha = (uint8_t)v;
		return app_set_color(a, &c);
	case PROP_LANG:
		app_set_lang(a, v);
		break;
	case PROP_BUTTONS:
		a->set.buttons = v;
		break;
	case PROP_PRESSURE_SIZE:
		a->set.pressure_size = v;
		break;
	case PROP_PRESSURE_DENSITY:
		a->set.pressure_density = v;
		break;
	case PROP_TILT:
		a->set.tilt = v;
		break;
	case PROP_TEMPLATE_SCALE:
		a->set.tmpl_scale = v;
		if (a->tpick >= 0)
			app_template(a, TEMPLATE_TUNDRA, a->tpick);
		break;
	case PROP_DIR:
		a->dir = v;
		break;
	case PROP_EXPORT_KIND:
		a->exp_kind = v;
		app_export_fields(a);
		break;
	case PROP_EXPORT_ALL:
		a->exp_all = v;
		app_export_fields(a);
		break;
	case PROP_TRACE:
		a->trace_alpha = v;
		break;
	}
	app_pen(a);
	return 0;
}

static int app_capture(struct app *a, struct key k) {
	struct binding b = {a->capture, 0, {{0, 0}}};
	int clash;

	if (k.code == KEY_ESC && !k.mods) {
		a->capture = -1;
		a->ncap = 0;
		return 0;
	}
	if (k.code == KEY_ENTER && !k.mods && a->ncap) {
		b.n = a->ncap;
		memcpy(b.k, a->cap, sizeof(b.k));
		if (keys_set(&a->set.keys, a->capture, &b, 1, &clash) < 0) {
			app_say(a, TEXT_ERR_SETTING_CLASH,
			        clash >= 0 ? text_get(&a->text, act_texts[clash]) : "",
			        NULL);
			a->ncap = 0;
			return -2;
		}
		a->capture = -1;
		a->ncap = 0;
		a->req = REQ_SETTINGS;
		return 0;
	}
	if (a->ncap < KEYS_SEQ)
		a->cap[a->ncap++] = k;
	return 0;
}

static int app_text_key(struct app *a, struct key k) {
	struct field *f = &a->field[a->focus];

	if (k.mods & (KEY_CTRL | KEY_ALT))
		return 0;
	if (k.code == KEY_BACKSPACE) {
		while (f->len > 0 && ((unsigned char)f->s[f->len - 1] & 0xc0) == 0x80)
			f->len--;
		if (f->len > 0)
			f->len--;
		f->s[f->len] = 0;
		return 0;
	}
	if (k.code == KEY_TAB) {
		a->focus = (a->focus + 1) % a->nfields;
		return 0;
	}
	if (k.code >= KEY_ESC || k.code < ' ' ||
	    (f->numeric && (k.code < '0' || k.code > '9')))
		return 0;
	{
		char buf[8];
		size_t n;

		if (k.code < 0x80) {
			buf[0] = (char)k.code;
			n = 1;
		} else if (k.code < 0x800) {
			buf[0] = (char)(0xc0 | k.code >> 6);
			buf[1] = (char)(0x80 | (k.code & 0x3f));
			n = 2;
		} else if (k.code < 0x10000) {
			buf[0] = (char)(0xe0 | k.code >> 12);
			buf[1] = (char)(0x80 | (k.code >> 6 & 0x3f));
			buf[2] = (char)(0x80 | (k.code & 0x3f));
			n = 3;
		} else {
			buf[0] = (char)(0xf0 | k.code >> 18);
			buf[1] = (char)(0x80 | (k.code >> 12 & 0x3f));
			buf[2] = (char)(0x80 | (k.code >> 6 & 0x3f));
			buf[3] = (char)(0x80 | (k.code & 0x3f));
			n = 4;
		}
		if ((size_t)f->len + n < sizeof(f->s)) {
			memcpy(f->s + f->len, buf, n);
			f->len += (int)n;
			f->s[f->len] = 0;
		}
	}
	return 0;
}

int app_key(struct app *a, struct key k) {
	int act, count = 1;

	if (!a->doc)
		return -2;
	if (a->dlg == DLG_SETTINGS && a->capture >= 0)
		return app_capture(a, k);
	if (a->dlg != DLG_NONE) {
		if (k.code == KEY_ESC && !k.mods)
			return app_cmd(a, CMD_CANCEL);
		if (k.code == KEY_ENTER && !k.mods)
			return app_cmd(a, CMD_OK);
		return a->nfields ? app_text_key(a, k) : 0;
	}
	if (a->menu >= 0 || a->popup) {
		if (k.code == KEY_ESC && !k.mods) {
			a->menu = -1;
			a->popup = 0;
		}
		return 0;
	}
	if (a->edit)
		return k.code == KEY_ESC && !k.mods ? app_act(a, ACT_LAYOUT_DONE, 1)
		                                    : 0;
	act = keys_feed(&a->set.keys, &a->seq, k, &count);
	if (act < 0)
		return 0;
	return app_act(a, act, count);
}

uint64_t app_tick(struct app *a, uint64_t now) {
	int ai = app_anim(a);
	uint64_t t, total = 0;
	const struct doc_anim *an;

	a->now = now;
	if (!a->playing || ai < 0)
		return 0;
	an = &a->doc->anims[ai];
	for (int k = 0; k < an->n; k++)
		total += (uint64_t)a->doc->frames[an->first + k].duration;
	if (!total)
		return 0;
	t = now - a->start;
	if (!an->loop && t >= total)
		return 0;
	t %= total;
	for (int k = 0; k < an->n; k++) {
		uint64_t len = (uint64_t)a->doc->frames[an->first + k].duration;

		if (t < len)
			return now + (len - t);
		t -= len;
	}
	return 0;
}

int app_take_req(struct app *a) {
	int r = a->req;

	a->req = REQ_NONE;
	return r;
}

void app_saved(struct app *a, const char *path) {
	if (path)
		snprintf(a->path, sizeof(a->path), "%s", path);
	a->saved = doc_version(a->doc);
}

size_t app_settings(const struct app *a, char *out, size_t n) {
	return settings_write(&a->set, out, n);
}

int app_export(struct app *a, void **out, size_t *len, char *err) {
	struct export_opts o = {a->exp_kind,
	                        a->ed.frame,
	                        app_anim(a),
	                        a->exp_all,
	                        a->exp_cols,
	                        a->exp_scale,
	                        a->other ? a->other : a->theme};

	*out = NULL;
	*len = 0;
	err[0] = 0;
	if (doc_flush(a->doc) < 0)
		return -1;
	return export_build(a->doc, &o, out, len, err);
}

void app_export_name(const struct app *a, char *out, size_t n) {
	const char *path =
	    app_shown(a) ? app_shown(a) : text_get(&a->text, TEXT_DIALOG_UNTITLED);
	const char *base = app_base(path), *dot;
	int ai = app_anim(a), k = a->exp_kind;
	char tail[TTOA_NAME_MAX + 32] = "";

	if (!(dot = strrchr(base, '.')) || dot == base)
		dot = base + strlen(base);
	if (ai >= 0 && k != EXPORT_TOA && !(k == EXPORT_SHEET && a->exp_all))
		snprintf(tail, sizeof(tail), "-%s", a->doc->anims[ai].name);
	if (ai >= 0 && k == EXPORT_PNG)
		snprintf(tail + strlen(tail), sizeof(tail) - strlen(tail), "-%d",
		         a->ed.frame - a->doc->anims[ai].first + 1);
	if (k == EXPORT_SHEET)
		snprintf(tail + strlen(tail), sizeof(tail) - strlen(tail), "-sheet");
	snprintf(out, n, "%.*s%s.%s", (int)(dot - path), path, tail, export_ext(k));
}

void app_export_done(struct app *a, const char *path, int rc, const char *why) {
	if (rc == 0)
		app_say(a, TEXT_STATUS_EXPORTED, path, NULL);
	else if (rc == -1)
		app_say(a, TEXT_ERR_MEMORY, NULL, NULL);
	else if (why && why[0])
		app_say(a, TEXT_ERR_EXPORT, path, why);
	else
		app_say(a, TEXT_ERR_EXPORT_SIZE, NULL, NULL);
}

int app_imports(const void *buf, size_t len) {
	return decode_png(buf, len) || ase_is(buf, len) || import_is_toa(buf, len);
}

static const int app_ase_why[] = {
    [IMPORT_COLORS] = TEXT_ERR_ASE_COLORS,
    [IMPORT_SIZE] = TEXT_ERR_ASE_SIZE,
    [IMPORT_BROKEN] = TEXT_ERR_ASE_BROKEN,
    [IMPORT_OPACITY] = TEXT_ERR_ASE_OPACITY,
    [IMPORT_BLEND] = TEXT_ERR_ASE_BLEND,
    [IMPORT_ORDER] = TEXT_ERR_ASE_ORDER,
    [IMPORT_EXTERNAL] = TEXT_ERR_ASE_EXTERNAL,
};

static int app_ase(struct app *a, const void *buf, size_t len, const char *path,
                   char *err) {
	char anim[TTOA_NAME_MAX + 1];
	struct doc *d;
	int rc, why;

	import_name(path, anim, sizeof(anim));
	rc = ase_import(buf, len, text_get(&a->text, TEXT_LAYERS_LAYER), anim, &d,
	                &why);
	if (rc == -2)
		snprintf(err, DOC_ERR, "%s",
		         text_get(&a->text, why > IMPORT_OK && why <= IMPORT_EXTERNAL
		                                ? app_ase_why[why]
		                                : TEXT_ERR_ASE_BROKEN));
	if (rc < 0)
		return rc;
	if (a->dlg == DLG_IMPORT)
		app_close(a);
	return app_imported(a, d, path);
}

static int app_toa(struct app *a, const void *buf, size_t len, const char *path,
                   char *err) {
	char layer[DOC_LABEL + 1];
	const char *one[] = {"1"};
	struct doc *d;
	int rc, why;

	text_fill(layer, sizeof(layer), text_get(&a->text, TEXT_LAYERS_LAYER), one,
	          1);
	if ((rc = import_toa(buf, len, layer, &d, &why, err)) == -2 && !err[0])
		snprintf(err, DOC_ERR, "%s", text_get(&a->text, TEXT_ERR_ASE_SIZE));
	if (rc < 0)
		return rc;
	if (a->dlg == DLG_IMPORT)
		app_close(a);
	return app_imported(a, d, path);
}

int app_read(struct app *a, const void *buf, size_t len, const char *path,
             char *err) {
	struct image *im;
	struct doc *d;
	int rc;

	err[0] = 0;
	if (ase_is(buf, len))
		return app_ase(a, buf, len, path, err);
	if (import_is_toa(buf, len))
		return app_toa(a, buf, len, path, err);
	if (!decode_png(buf, len)) {
		if ((rc = project_load(buf, len, &d, err)) < 0)
			return rc;
		return app_open(a, d, path);
	}
	if (!(im = calloc(1, sizeof(*im))))
		return -1;
	if ((rc = decode_image(buf, len, im, err)) < 0) {
		free(im);
		if (rc == -2 && !err[0])
			snprintf(err, DOC_ERR, "%s",
			         text_get(&a->text, TEXT_ERR_IMAGE_SIZE));
		return rc;
	}
	if (!a->doc && (rc = app_new_doc(a, APP_NEW, APP_NEW)) < 0) {
		image_free(im);
		free(im);
		return rc;
	}
	app_drop_import(a);
	a->img = im;
	snprintf(a->img_from, sizeof(a->img_from), "%s", path);
	return app_dialog(a, DLG_IMPORT, 0);
}

const char *app_shown(const struct app *a) {
	return a->path[0] ? a->path : a->from[0] ? a->from : NULL;
}

const char *app_base(const char *path) {
	const char *base = path;

	for (const char *p = path; *p; p++)
		if (*p == '/' || *p == '\\')
			base = p + 1;
	return base;
}

void app_project_name(const char *path, char *out, size_t n) {
	const char *base = app_base(path), *dot;

	if (!(dot = strrchr(base, '.')) || dot == base)
		dot = base + strlen(base);
	snprintf(out, n, "%.*s.toap", (int)(dot - path), path);
}

const char *app_ref_path(const struct app *a) {
	const struct doc *d = a->doc;

	if (!d || d->nrefs < 1)
		return NULL;
	return d->refs[a->ref < d->nrefs ? a->ref : d->nrefs - 1];
}

const struct ref *app_ref_shown(const struct app *a) {
	const char *p = app_ref_path(a);

	return p ? refs_get(&a->refs, p) : NULL;
}

const char *app_traced(const struct app *a) {
	if (!a->doc || !a->trace[0] || doc_ref_find(a->doc, a->trace) < 0)
		return NULL;
	return a->trace;
}

const char *app_ref_wanted(const struct app *a) {
	const char *p = app_ref_path(a), *t = app_traced(a);

	if (p && !refs_get(&a->refs, p))
		return p;
	if (t && !refs_get(&a->refs, t))
		return t;
	return NULL;
}

static int app_absolute(const char *p) {
	return p[0] == '/' || p[0] == '\\' ||
	       (((p[0] | 0x20) >= 'a' && (p[0] | 0x20) <= 'z') && p[1] == ':');
}

void app_ref_file(const struct app *a, const char *path, char *out, size_t n) {
	const char *base = app_base(a->path);

	if (app_absolute(path) || base == a->path)
		snprintf(out, n, "%s", path);
	else
		snprintf(out, n, "%.*s%s", (int)(base - a->path), a->path, path);
}

static const char *app_ref_keep(const struct app *a, const char *path) {
	const char *p = app_ref_path(a), *t = app_traced(a);

	return p && strcmp(p, path) ? p : t;
}

int app_ref_loaded(struct app *a, const char *path, const void *buf,
                   size_t len) {
	char err[DECODE_ERR];
	int rc = refs_put(&a->refs, path, buf, len, app_ref_keep(a, path), err);

	return rc == -1 ? app_fail(a, -1, -1) : 0;
}

int app_ref_add(struct app *a, const char *path, const void *buf, size_t len,
                char *err) {
	const struct ref *r;
	int k, rc;

	err[0] = 0;
	if (!a->doc)
		return -2;
	rc = refs_put(&a->refs, path, buf, len, app_ref_keep(a, path), err);
	r = refs_get(&a->refs, path);
	if (rc < 0 || !r || r->bad) {
		if (rc == -2 && !err[0])
			snprintf(err, DOC_ERR, "%s",
			         text_get(&a->text, TEXT_ERR_IMAGE_SIZE));
		return rc < 0 ? rc : -2;
	}
	if ((k = doc_ref_add(a->doc, path)) < 0)
		return app_fail(a, k, TEXT_ERR_FULL);
	a->ref = k;
	a->ref_zoom = 0;
	return 0;
}

void app_ref_view(const struct app *a, const struct ref *r, struct rect box,
                  int *z, int *x, int *y) {
	if (a->ref_zoom) {
		*z = a->ref_zoom;
		*x = box.x + a->ref_x;
		*y = box.y + a->ref_y;
		return;
	}
	*z = refs_fit(r->im.w, r->im.h, box.w, box.h);
	*x = box.x + (box.w - (int)((long)r->im.w * *z / REFS_UNIT)) / 2;
	*y = box.y + (box.h - (int)((long)r->im.h * *z / REFS_UNIT)) / 2;
}

void app_ref_zoom(struct app *a, struct rect box, int up, int px, int py) {
	const struct ref *r = app_ref_shown(a);
	int z, x, y, nz;

	if (!r || r->bad)
		return;
	app_ref_view(a, r, box, &z, &x, &y);
	nz = refs_zoom_step(z, up);
	a->ref_x = px - (int)((long)(px - x) * nz / z) - box.x;
	a->ref_y = py - (int)((long)(py - y) * nz / z) - box.y;
	a->ref_zoom = nz;
}

static int app_pick_argb(struct app *a, uint32_t c) {
	struct doc *d = a->doc;
	struct doc_color dc = {0};
	uint32_t argb[TTOAP_PALETTE_MAX];
	int v;

	theme_palette(a->theme, d, a->ed.frame, argb);
	for (v = 1; v < d->npal; v++)
		if (argb[v] == c)
			break;
	if (v == d->npal && d->npal < TTOAP_PALETTE_MAX) {
		dc.c.kind = TTOA_FIXED;
		dc.c.alpha = (uint8_t)(c >> 24);
		dc.c.r = (uint8_t)(c >> 16);
		dc.c.g = (uint8_t)(c >> 8);
		dc.c.b = (uint8_t)c;
		if ((v = doc_pal_add(d, &dc)) < 0)
			return app_fail(a, v, -1);
	} else if (v == d->npal) {
		v = refs_nearest(argb, d->npal, c);
	}
	if (v < 1)
		return 0;
	a->ed.color[0] = v;
	a->lo = a->hi = v;
	return 0;
}

int app_ref_pick(struct app *a, struct rect box, int px, int py) {
	const struct ref *r = app_ref_shown(a);
	int z, x, y;
	long ix, iy;
	uint32_t c;

	if (!r || r->bad)
		return 0;
	app_ref_view(a, r, box, &z, &x, &y);
	if (px < x || py < y)
		return 0;
	ix = (long)(px - x) * REFS_UNIT / z;
	iy = (long)(py - y) * REFS_UNIT / z;
	if (ix >= r->im.w || iy >= r->im.h)
		return 0;
	c = r->im.argb[(size_t)iy * (size_t)r->im.w + (size_t)ix];
	if (c >> 24 < 128)
		return 0;
	return app_pick_argb(a, c | 0xff000000u);
}

void app_trace_sync(struct app *a) {
	const char *t = app_traced(a);
	const struct ref *r = t ? refs_get(&a->refs, t) : NULL;
	const struct doc *d = a->doc;
	uint32_t *px;

	if (!r || r->bad || !d) {
		if (a->trace_px) {
			free(a->trace_px);
			a->trace_px = NULL;
			a->trace_serial++;
		}
		return;
	}
	if (a->trace_px && a->trace_src == r->serial && a->trace_w == d->w &&
	    a->trace_h == d->h)
		return;
	if (!(px = malloc((size_t)d->w * (size_t)d->h * sizeof(*px))))
		return;
	refs_trace(&r->im, d->w, d->h, px);
	free(a->trace_px);
	a->trace_px = px;
	a->trace_w = d->w;
	a->trace_h = d->h;
	a->trace_src = r->serial;
	a->trace_serial++;
}
