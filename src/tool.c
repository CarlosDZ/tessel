#include "tool.h"

#include <stdlib.h>
#include <string.h>

#define TOOL_REACH (TTOA_SIZE_MAX * 2)

void ed_init(struct ed *e, struct doc *d) {
	memset(e, 0, sizeof(*e));
	e->doc = d;
	e->color[0] = d->npal > 1 ? 1 : 0;
	e->size = 1;
}

void ed_free(struct ed *e) {
	if (e->down)
		doc_cancel(e->doc);
	paint_end(e);
	e->down = 0;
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
	struct doc_sel s = {1, d->sel.r, NULL};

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

static int tool_replace(struct ed *e, int from, int to, int unused) {
	(void)unused;
	return paint_replace(e, from, to);
}

static int tool_select_down(struct ed *e, const struct ev *ev) {
	struct doc *d = e->doc;
	struct doc_sel s = {0, {0, 0, 0, 0}, NULL};
	int x = ev->x, y = ev->y;

	if (doc_begin(d) < 0)
		return -1;
	e->x0 = x;
	e->y0 = y;
	if (d->sel.on && x >= d->sel.r.x && y >= d->sel.r.y &&
	    x < d->sel.r.x + d->sel.r.w && y < d->sel.r.y + d->sel.r.h) {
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
	default:
		break;
	}
	if (!doc_editable(d, e->layer))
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
	if (e->tool == TOOL_ERASER)
		v = 0;
	if ((e->tool == TOOL_PENCIL || e->tool == TOOL_ERASER
	         ? paint_stamp(e, x, y, v)
	         : tool_shape(e, x, y, v)) < 0)
		return tool_fail(e, -1);
	return doc_flush(d);
}

static int tool_move(struct ed *e, const struct ev *ev) {
	struct doc *d = e->doc;
	int x = ev->x, y = ev->y, v = e->color[e->button ? 1 : 0];

	if (e->tool == TOOL_SELECT) {
		struct doc_sel s = {0, {0, 0, 0, 0}, NULL};

		if (e->moving) {
			struct rect r = d->sel.r;

			r.x = e->sx + x - e->x0;
			r.y = e->sy + y - e->y0;
			if (sel_place(e, d->sel.flt, r) < 0)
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
	if (e->tool == TOOL_PENCIL || e->tool == TOOL_ERASER) {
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

	int freehand = e->tool == TOOL_PENCIL || e->tool == TOOL_ERASER;

	if ((!freehand || ev->x != e->lx || ev->y != e->ly) &&
	    (rc = tool_move(e, ev)) < 0)
		return rc;
	if (e->tool == TOOL_SELECT && !e->moving && ev->x == e->x0 &&
	    ev->y == e->y0) {
		struct doc_sel none = {0, {0, 0, 0, 0}, NULL};

		if (doc_sel_set(d, &none) < 0)
			return tool_fail(e, -1);
	}
	doc_end(d);
	paint_end(e);
	e->down = 0;
	e->moving = 0;
	return doc_flush(d);
}

int ed_event(struct ed *e, const struct ev *in) {
	struct ev ev = *in;

	ev.x = tool_clamp(ev.x);
	ev.y = tool_clamp(ev.y);
	switch (ev.kind) {
	case EV_DOWN:
		return e->down ? 0 : tool_down(e, &ev);
	case EV_MOVE:
		return e->down ? tool_move(e, &ev) : 0;
	case EV_UP:
		return e->down && ev.button == e->button ? tool_up(e, &ev) : 0;
	case EV_CANCEL:
		if (e->down)
			tool_fail(e, 0);
		return 0;
	}
	return -2;
}

int ed_undo(struct ed *e) {
	if (e->down)
		return -2;
	return doc_undo(e->doc);
}

int ed_redo(struct ed *e) {
	if (e->down)
		return -2;
	return doc_redo(e->doc);
}

int ed_tool(struct ed *e, enum tool t) {
	if (e->down || t < TOOL_PENCIL || t > TOOL_SELECT)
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
