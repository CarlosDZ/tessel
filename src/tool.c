#include "tool.h"

#include <stdlib.h>
#include <string.h>

#define TOOL_REACH (TTOA_SIZE_MAX * 2)
#define TOOL_TILT_MIN 10

static const int16_t tool_sin[91] = {
    0,    18,   36,   54,   71,   89,   107,  125,  143,  160,  178,  195,
    213,  230,  248,  265,  282,  299,  316,  333,  350,  367,  384,  400,
    416,  433,  449,  465,  481,  496,  512,  527,  543,  558,  573,  587,
    602,  616,  630,  644,  658,  672,  685,  698,  711,  724,  737,  749,
    761,  773,  784,  796,  807,  818,  828,  839,  849,  859,  868,  878,
    887,  896,  904,  912,  920,  928,  935,  943,  949,  956,  962,  968,
    974,  979,  984,  989,  994,  998,  1002, 1005, 1008, 1011, 1014, 1016,
    1018, 1020, 1022, 1023, 1023, 1024, 1024};

void ed_init(struct ed *e, struct doc *d) {
	memset(e, 0, sizeof(*e));
	e->doc = d;
	e->color[0] = d->npal > 1 ? 1 : 0;
	e->size = 1;
	e->angle = 45;
	e->sym_x2 = d->w;
	e->sym_y2 = d->h;
	e->pattern = 4;
	e->density = 8;
	e->pen_size = e->pen_density = e->pen_tilt = 1;
}

static int tool_sine(int deg) {
	deg = (deg % 360 + 360) % 360;
	if (deg <= 90)
		return tool_sin[deg];
	if (deg <= 180)
		return tool_sin[180 - deg];
	if (deg <= 270)
		return -tool_sin[deg - 180];
	return -tool_sin[360 - deg];
}

static int tool_freehand(enum tool t) {
	return t == TOOL_PENCIL || t == TOOL_ERASER || t == TOOL_DITHER ||
	       t == TOOL_SHADE;
}

int tool_tip(const struct ed *e, uint8_t *tip, int *ox, int *oy) {
	int brushed = tool_freehand(e->tool) || e->tool == TOOL_LINE ||
	              e->tool == TOOL_RECT || e->tool == TOOL_ELLIPSE;

	return paint_tip(e->brush, brushed ? e->size : 1, tool_sine(e->angle + 90),
	                 -tool_sine(e->angle), tip, ox, oy);
}

static void tool_pen(struct ed *e, const struct ev *ev) {
	int p = ev->pressure < 0              ? 0
	        : ev->pressure > PRESSURE_MAX ? PRESSURE_MAX
	                                      : ev->pressure;
	int pressed = ev->axes & AXIS_PRESSURE && tool_freehand(e->tool);
	int size = e->size < 1 ? 1 : e->size > BRUSH_MAX ? BRUSH_MAX : e->size;

	e->dab = size;
	if (pressed && e->pen_size)
		e->dab = 1 + ((size - 1) * p + PRESSURE_MAX / 2) / PRESSURE_MAX;
	e->dots = e->density < 1 ? 1 : e->density > 16 ? 16 : e->density;
	if (pressed && e->pen_density)
		e->dots = 4 + (12 * p + PRESSURE_MAX / 2) / PRESSURE_MAX;
	e->nib_x = tool_sine(e->angle + 90);
	e->nib_y = -tool_sine(e->angle);
	if (ev->axes & AXIS_TILT && e->pen_tilt &&
	    abs(ev->tilt_x) + abs(ev->tilt_y) >= TOOL_TILT_MIN) {
		e->nib_x = ev->tilt_x;
		e->nib_y = ev->tilt_y;
	}
}

void ed_free(struct ed *e) {
	if (e->down)
		doc_cancel(e->doc);
	paint_end(e);
	e->down = 0;
	free(e->clip.px);
	memset(&e->clip, 0, sizeof(e->clip));
}

static int tool_clamp(int v) {
	return v < -TOOL_REACH ? -TOOL_REACH : v > TOOL_REACH ? TOOL_REACH : v;
}

static int tool_sign(int v) { return v < 0 ? -1 : 1; }

static void tool_constrain(const struct ed *e, unsigned mods, int *x, int *y) {
	int dx = *x - e->x0, dy = *y - e->y0, ax = abs(dx), ay = abs(dy);
	int m = ax > ay ? ax : ay;

	if (!(mods & MOD_SHIFT))
		return;
	if (e->tool == TOOL_LINE && ax > 2 * ay) {
		*y = e->y0;
	} else if (e->tool == TOOL_LINE && ay > 2 * ax) {
		*x = e->x0;
	} else {
		*x = e->x0 + tool_sign(dx) * m;
		*y = e->y0 + tool_sign(dy) * m;
	}
}

static int tool_shape(struct ed *e, int x, int y, int v) {
	switch (e->tool) {
	case TOOL_LINE:
		return paint_line(e, e->x0, e->y0, x, y, v, 0);
	case TOOL_RECT:
		return paint_rect(e, e->x0, e->y0, x, y, v);
	case TOOL_ELLIPSE:
		return paint_ellipse(e, e->x0, e->y0, x, y, v);
	default:
		return 0;
	}
}

static struct rect tool_drag(const struct ed *e, int x, int y) {
	const struct doc *d = e->doc;
	int x0 = e->x0 < x ? e->x0 : x, x1 = e->x0 < x ? x : e->x0;
	int y0 = e->y0 < y ? e->y0 : y, y1 = e->y0 < y ? y : e->y0;

	x0 = x0 < 0 ? 0 : x0;
	y0 = y0 < 0 ? 0 : y0;
	x1 = x1 >= d->w ? d->w - 1 : x1;
	y1 = y1 >= d->h ? d->h - 1 : y1;
	if (x1 < x0 || y1 < y0)
		return (struct rect){0, 0, 0, 0};
	return (struct rect){x0, y0, x1 - x0 + 1, y1 - y0 + 1};
}

static int tool_drop_in(struct doc *d) {
	struct doc_sel s = {1, d->sel.r, d->sel.mask, NULL};

	return d->sel.flt ? doc_sel_set(d, &s) : 0;
}

static int tool_fail(struct ed *e, int rc) {
	doc_cancel(e->doc);
	paint_end(e);
	e->down = 0;
	doc_flush(e->doc);
	return rc;
}

static int tool_once(struct ed *e, int (*fn)(struct ed *, int, int, int), int a,
                     int b, int c) {
	struct doc *d = e->doc;

	if (doc_begin(d) < 0)
		return -1;
	if (tool_drop_in(d) < 0 || fn(e, a, b, c) < 0)
		return tool_fail(e, -1);
	doc_end(d);
	paint_end(e);
	return doc_flush(d);
}

static int tool_pixel(struct ed *e, int x, int y, int v) {
	return paint_plot(e, x, y, v);
}

int ed_pixel(struct ed *e, int x, int y, int v) {
	struct doc *d = e->doc;

	if (e->down || x < 0 || y < 0 || x >= d->w || y >= d->h ||
	    !doc_editable(d, e->layer))
		return -2;
	return tool_once(e, tool_pixel, x, y, v);
}

static int tool_replace(struct ed *e, int from, int to, int unused) {
	(void)unused;
	return paint_replace(e, from, to);
}

static struct mask *tool_union(const struct doc *d, struct rect u,
                               const uint8_t *seen, int add) {
	struct mask *m = mask_new(u.w, u.h);

	if (!m)
		return NULL;
	for (int y = 0; y < u.h; y++)
		for (int x = 0; x < u.w; x++) {
			int px = u.x + x, py = u.y + y;
			int in = px >= 0 && py >= 0 && px < d->w && py < d->h &&
			         seen[(size_t)py * (size_t)d->w + (size_t)px];

			m->m[y * u.w + x] =
			    (uint8_t)(in || (add && doc_sel_has(&d->sel, px, py)));
		}
	return m;
}

static int tool_wand(struct ed *e, const struct ev *ev) {
	struct doc *d = e->doc;
	struct doc_sel s = {0, {0, 0, 0, 0}, NULL, NULL};
	int x = ev->x, y = ev->y, rc = 0;

	if (doc_begin(d) < 0)
		return -1;
	if (tool_drop_in(d) < 0)
		return tool_fail(e, -1);
	if (x >= 0 && y >= 0 && x < d->w && y < d->h) {
		uint8_t *seen = paint_region(e, x, y, 0);
		int x0 = d->w, y0 = d->h, x1 = -1, y1 = -1, full = 1;
		int add = ev->mods & MOD_SHIFT && d->sel.on;

		if (!seen)
			return tool_fail(e, -1);
		for (int py = 0; py < d->h; py++)
			for (int px = 0; px < d->w; px++)
				if (seen[(size_t)py * (size_t)d->w + (size_t)px]) {
					x0 = px < x0 ? px : x0;
					y0 = py < y0 ? py : y0;
					x1 = px > x1 ? px : x1;
					y1 = py > y1 ? py : y1;
				}
		s.on = 1;
		s.r = (struct rect){x0, y0, x1 - x0 + 1, y1 - y0 + 1};
		if (add) {
			int ux = d->sel.r.x < x0 ? d->sel.r.x : x0;
			int uy = d->sel.r.y < y0 ? d->sel.r.y : y0;
			int ur = d->sel.r.x + d->sel.r.w > x1 + 1 ? d->sel.r.x + d->sel.r.w
			                                          : x1 + 1;
			int ub = d->sel.r.y + d->sel.r.h > y1 + 1 ? d->sel.r.y + d->sel.r.h
			                                          : y1 + 1;

			s.r = (struct rect){ux, uy, ur - ux, ub - uy};
		}
		if (!(s.mask = tool_union(d, s.r, seen, add))) {
			free(seen);
			return tool_fail(e, -1);
		}
		for (int i = 0; i < s.r.w * s.r.h; i++)
			full &= s.mask->m[i];
		if (full) {
			mask_unref(s.mask);
			s.mask = NULL;
		}
		free(seen);
	}
	rc = doc_sel_set(d, &s);
	mask_unref(s.mask);
	if (rc < 0)
		return tool_fail(e, rc);
	doc_end(d);
	return doc_flush(d);
}

static int tool_select_down(struct ed *e, const struct ev *ev) {
	struct doc *d = e->doc;
	struct doc_sel s = {0, {0, 0, 0, 0}, NULL, NULL};
	int x = ev->x, y = ev->y;

	if (doc_begin(d) < 0)
		return -1;
	e->x0 = x;
	e->y0 = y;
	if (doc_sel_has(&d->sel, x, y)) {
		int rc = d->sel.flt ? 0 : sel_lift(e);

		if (rc == -2) {
			doc_cancel(d);
			return 0;
		}
		if (rc < 0)
			return tool_fail(e, rc);
		e->moving = 1;
		e->sx = d->sel.r.x;
		e->sy = d->sel.r.y;
	} else {
		s.r = tool_drag(e, x, y);
		s.on = s.r.w > 0;
		e->moving = 0;
		if (doc_sel_set(d, &s) < 0)
			return tool_fail(e, -1);
	}
	e->down = 1;
	e->button = ev->button;
	return doc_flush(d);
}

static int tool_down(struct ed *e, const struct ev *ev) {
	struct doc *d = e->doc;
	int x = ev->x, y = ev->y, v = e->color[ev->button ? 1 : 0];

	switch (e->tool) {
	case TOOL_PICK:
		if (x >= 0 && y >= 0 && x < d->w && y < d->h)
			e->color[ev->button ? 1 : 0] = doc_pixel(d, e->frame, x, y);
		return 0;
	case TOOL_REPLACE: {
		int from = doc_pixel(d, e->frame, x, y);

		if (x < 0 || y < 0 || x >= d->w || y >= d->h || !from || from == v)
			return 0;
		return tool_once(e, tool_replace, from, v, 0);
	}
	case TOOL_SELECT:
		return tool_select_down(e, ev);
	case TOOL_WAND:
		return tool_wand(e, ev);
	default:
		break;
	}
	if (!doc_editable(d, e->layer) ||
	    (e->tool == TOOL_SHADE && (e->ramp < 0 || e->ramp >= d->nramps)))
		return 0;
	if (e->tool == TOOL_FILL)
		return tool_once(e, paint_fill, x, y, v);
	if (doc_begin(d) < 0)
		return -1;
	if (tool_drop_in(d) < 0)
		return tool_fail(e, -1);
	e->down = 1;
	e->button = ev->button;
	e->x0 = e->lx = x;
	e->y0 = e->ly = y;
	e->mark = doc_mark(d);
	e->alt = e->color[ev->button ? 0 : 1];
	e->shade = ev->button ? 1 : -1;
	e->pp = e->pixel_perfect && e->size == 1 && tool_freehand(e->tool);
	e->pp_n = 0;
	if (e->tool == TOOL_SHADE &&
	    !(e->touched = calloc((size_t)d->w * (size_t)d->h, 1)))
		return tool_fail(e, -1);
	tool_pen(e, ev);
	if (e->tool == TOOL_ERASER)
		v = 0;
	if ((tool_freehand(e->tool) ? paint_dab(e, x, y, v)
	                            : tool_shape(e, x, y, v)) < 0)
		return tool_fail(e, -1);
	return doc_flush(d);
}

static int tool_move(struct ed *e, const struct ev *ev) {
	struct doc *d = e->doc;
	int x = ev->x, y = ev->y, v = e->color[e->button ? 1 : 0];

	if (e->tool == TOOL_SELECT) {
		struct doc_sel s = {0, {0, 0, 0, 0}, NULL, NULL};

		if (e->moving) {
			struct rect r = d->sel.r;

			r.x = e->sx + x - e->x0;
			r.y = e->sy + y - e->y0;
			if (sel_place(e, d->sel.flt, r, d->sel.mask) < 0)
				return tool_fail(e, -1);
			return doc_flush(d);
		}
		if (ev->mods & MOD_SHIFT) {
			int m = abs(x - e->x0) > abs(y - e->y0) ? abs(x - e->x0)
			                                        : abs(y - e->y0);

			x = e->x0 + tool_sign(x - e->x0) * m;
			y = e->y0 + tool_sign(y - e->y0) * m;
		}
		s.r = tool_drag(e, x, y);
		s.on = s.r.w > 0;
		if (doc_sel_set(d, &s) < 0)
			return tool_fail(e, -1);
		return 0;
	}
	if (e->tool == TOOL_ERASER)
		v = 0;
	if (tool_freehand(e->tool)) {
		tool_pen(e, ev);
		if (paint_line(e, e->lx, e->ly, x, y, v, 1) < 0)
			return tool_fail(e, -1);
		e->lx = x;
		e->ly = y;
		return doc_flush(d);
	}
	tool_constrain(e, ev->mods, &x, &y);
	if (doc_revert_to(d, e->mark) < 0 || tool_shape(e, x, y, v) < 0)
		return tool_fail(e, -1);
	return doc_flush(d);
}

static int tool_up(struct ed *e, const struct ev *ev) {
	struct doc *d = e->doc;
	int rc;

	int freehand = tool_freehand(e->tool);

	if ((!freehand || ev->x != e->lx || ev->y != e->ly) &&
	    (rc = tool_move(e, ev)) < 0)
		return rc;
	if (e->tool == TOOL_SELECT && !e->moving && ev->x == e->x0 &&
	    ev->y == e->y0) {
		struct doc_sel none = {0, {0, 0, 0, 0}, NULL, NULL};

		if (doc_sel_set(d, &none) < 0)
			return tool_fail(e, -1);
	}
	doc_end(d);
	paint_end(e);
	e->down = 0;
	e->moving = 0;
	return doc_flush(d);
}

static int tool_event(struct ed *e, const struct ev *ev) {
	switch (ev->kind) {
	case EV_DOWN:
		return e->down ? 0 : tool_down(e, ev);
	case EV_MOVE:
		return e->down ? tool_move(e, ev) : 0;
	case EV_UP:
		return e->down && ev->button == e->button ? tool_up(e, ev) : 0;
	case EV_CANCEL:
		if (e->down)
			tool_fail(e, 0);
		return 0;
	}
	return -2;
}

int ed_event(struct ed *e, const struct ev *in) {
	struct ev ev = *in;
	int rc;

	ev.x = tool_clamp(ev.x);
	ev.y = tool_clamp(ev.y);
	if (ev.kind == EV_DOWN && ev.eraser && !e->down && !e->erasing) {
		e->held = e->tool;
		e->tool = TOOL_ERASER;
		e->erasing = 1;
	}
	rc = tool_event(e, &ev);
	if (e->erasing && !e->down) {
		e->tool = e->held;
		e->erasing = 0;
	}
	return rc;
}

int ed_ready(struct ed *e) { return e->down ? -2 : ed_drop(e); }

int ed_settle(struct ed *e, int rc) {
	if (e->frame >= e->doc->nframes)
		e->frame = e->doc->nframes - 1;
	if (e->layer >= e->doc->nlayers)
		e->layer = e->doc->nlayers - 1;
	return rc;
}

int ed_undo(struct ed *e) {
	if (e->down)
		return -2;
	return ed_settle(e, doc_undo(e->doc));
}

int ed_redo(struct ed *e) {
	if (e->down)
		return -2;
	return ed_settle(e, doc_redo(e->doc));
}

int ed_tool(struct ed *e, enum tool t) {
	if (e->down || t < TOOL_PENCIL || t > TOOL_SHADE)
		return -2;
	e->tool = t;
	return 0;
}

int ed_layer(struct ed *e, int l) {
	if (e->down || l < 0 || l >= e->doc->nlayers)
		return -2;
	if (ed_drop(e) < 0)
		return -1;
	e->layer = l;
	return 0;
}

int ed_frame(struct ed *e, int f) {
	if (e->down || f < 0 || f >= e->doc->nframes)
		return -2;
	if (ed_drop(e) < 0)
		return -1;
	e->frame = f;
	return 0;
}

int ed_cycle(struct ed *e, int ramp, int dir, int ms, const char *name) {
	if (e->down)
		return -2;
	if (ed_drop(e) < 0)
		return -1;
	return doc_anim_cycle(e->doc, ramp, dir, ms, name);
}
