#include "tool.h"

#include <stdlib.h>
#include <string.h>

static int select_in(struct rect r, int x, int y) {
	return x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h;
}

int sel_inside(const struct doc *d, int x, int y) {
	return !d->sel.on || doc_sel_has(&d->sel, x, y);
}

static int select_src(const struct flt *f, int x, int y) {
	return select_in(f->src, x, y) &&
	       (!f->srcmask ||
	        f->srcmask->m[(y - f->src.y) * f->src.w + (x - f->src.x)]);
}

static struct rect select_union(struct rect a, struct rect b) {
	int x0 = a.x < b.x ? a.x : b.x, y0 = a.y < b.y ? a.y : b.y;
	int x1 = a.x + a.w > b.x + b.w ? a.x + a.w : b.x + b.w;
	int y1 = a.y + a.h > b.y + b.h ? a.y + a.h : b.y + b.h;

	return (struct rect){x0, y0, x1 - x0, y1 - y0};
}

static int select_base(const struct doc *d, const struct snap *s, int x,
                       int y) {
	const struct tile *t = s->t[y / 8 * d->cols + x / 8];

	return t ? t->px[y % 8 * 8 + x % 8] : 0;
}

int sel_lift(struct ed *e) {
	struct doc *d = e->doc;
	struct rect r = d->sel.r;
	struct tile **c = doc_cel(d, e->frame, e->layer);
	struct doc_sel s;
	struct snap *base;
	struct flt *f;
	int rc;

	if (!d->sel.on || d->sel.flt || !doc_editable(d, e->layer))
		return -2;
	if (!(f = flt_new(r.w, r.h)))
		return -1;
	base = malloc(sizeof(*base) + (size_t)d->ncells * sizeof(struct tile *));
	if (!base) {
		flt_unref(f);
		return -1;
	}
	base->refs = 1;
	base->n = d->ncells;
	for (int i = 0; i < d->ncells; i++)
		base->t[i] = c ? tile_ref(c[i]) : NULL;
	f->base = base;
	f->frame = e->frame;
	f->layer = e->layer;
	f->src = r;
	if ((f->srcmask = d->sel.mask))
		f->srcmask->refs++;
	for (int y = 0; y < r.h; y++)
		for (int x = 0; x < r.w; x++)
			if (doc_sel_has(&d->sel, r.x + x, r.y + y))
				f->px[y * r.w + x] =
				    (uint8_t)doc_get(d, e->frame, e->layer, r.x + x, r.y + y);
	s = (struct doc_sel){1, r, d->sel.mask, f};
	rc = doc_sel_set(d, &s);
	flt_unref(f);
	return rc;
}

int sel_place(struct ed *e, struct flt *f, struct rect r, struct mask *m) {
	struct doc *d = e->doc;
	struct rect u = select_union(select_union(f->src, d->sel.r), r);
	struct doc_sel s = {1, r, m, f};

	for (int y = u.y; y < u.y + u.h; y++)
		for (int x = u.x; x < u.x + u.w; x++) {
			int v;

			if (x < 0 || y < 0 || x >= d->w || y >= d->h)
				continue;
			v = select_src(f, x, y) ? 0 : select_base(d, f->base, x, y);
			if (select_in(r, x, y) && f->px[(y - r.y) * f->w + (x - r.x)])
				v = f->px[(y - r.y) * f->w + (x - r.x)];
			if (doc_put(d, f->frame, f->layer, x, y, v) < 0)
				return -1;
		}
	return doc_sel_set(d, &s);
}

static int select_step_end(struct doc *d, int rc) {
	if (rc < 0) {
		doc_cancel(d);
		doc_flush(d);
		return rc;
	}
	doc_end(d);
	return doc_flush(d);
}

int ed_drop(struct ed *e) {
	struct doc *d = e->doc;
	struct doc_sel s = {1, d->sel.r, d->sel.mask, NULL};

	if (!d->sel.flt)
		return 0;
	if (doc_begin(d) < 0)
		return -1;
	return select_step_end(d, doc_sel_set(d, &s));
}

int ed_select_all(struct ed *e) {
	struct doc *d = e->doc;
	struct doc_sel s = {1, {0, 0, d->w, d->h}, NULL, NULL};

	if (doc_begin(d) < 0)
		return -1;
	return select_step_end(d, doc_sel_set(d, &s));
}

int ed_select_none(struct ed *e) {
	struct doc *d = e->doc;
	struct doc_sel s = {0, {0, 0, 0, 0}, NULL, NULL};

	if (doc_begin(d) < 0)
		return -1;
	return select_step_end(d, doc_sel_set(d, &s));
}

static int select_lifted(struct ed *e) {
	struct doc *d = e->doc;
	int rc;

	if (d->sel.flt)
		return 0;
	if ((rc = sel_lift(e)) < 0)
		return rc;
	return 0;
}

int ed_clear(struct ed *e) {
	struct doc *d = e->doc;
	struct doc_sel s = {1, d->sel.r, d->sel.mask, NULL};
	struct flt *f;
	int rc = 0;

	if (!d->sel.on || !doc_editable(d, e->layer))
		return -2;
	if (doc_begin(d) < 0)
		return -1;
	if ((rc = select_lifted(e)) < 0)
		return select_step_end(d, rc);
	if (!(f = flt_new(d->sel.r.w, d->sel.r.h)))
		return select_step_end(d, -1);
	f->base = d->sel.flt->base;
	f->base->refs++;
	f->frame = d->sel.flt->frame;
	f->layer = d->sel.flt->layer;
	f->src = d->sel.flt->src;
	if ((f->srcmask = d->sel.flt->srcmask))
		f->srcmask->refs++;
	rc = sel_place(e, f, d->sel.r, d->sel.mask);
	flt_unref(f);
	if (rc == 0)
		rc = doc_sel_set(d, &s);
	return select_step_end(d, rc);
}

static void select_from(int kind, int w, int h, int x, int y, int *sx,
                        int *sy) {
	*sx = x;
	*sy = y;
	switch (kind) {
	case 0:
		*sx = w - 1 - x;
		break;
	case 1:
		*sy = h - 1 - y;
		break;
	case 2:
		*sx = y;
		*sy = h - 1 - x;
		break;
	case 3:
		*sx = w - 1 - y;
		*sy = x;
		break;
	}
}

static int select_transform(struct ed *e, int kind) {
	struct doc *d = e->doc;
	struct flt *o, *f;
	struct mask *m = NULL;
	struct rect r;
	int rc;

	if (!d->sel.on || !doc_editable(d, e->layer))
		return -2;
	if (doc_begin(d) < 0)
		return -1;
	if ((rc = select_lifted(e)) < 0)
		return select_step_end(d, rc);
	o = d->sel.flt;
	r = d->sel.r;
	if (kind >= 2) {
		r = (struct rect){r.x + (r.w - r.h) / 2, r.y + (r.h - r.w) / 2, r.h,
		                  r.w};
	}
	if (!(f = flt_new(r.w, r.h)) ||
	    (d->sel.mask && !(m = mask_new(r.w, r.h)))) {
		flt_unref(f);
		return select_step_end(d, -1);
	}
	f->base = o->base;
	f->base->refs++;
	f->frame = o->frame;
	f->layer = o->layer;
	f->src = o->src;
	if ((f->srcmask = o->srcmask))
		f->srcmask->refs++;
	for (int y = 0; y < f->h; y++)
		for (int x = 0; x < f->w; x++) {
			int sx, sy;

			select_from(kind, o->w, o->h, x, y, &sx, &sy);
			f->px[y * f->w + x] = o->px[sy * o->w + sx];
			if (m)
				m->m[y * f->w + x] = d->sel.mask->m[sy * o->w + sx];
		}
	rc = sel_place(e, f, r, m);
	flt_unref(f);
	mask_unref(m);
	return select_step_end(d, rc);
}

int ed_flip(struct ed *e, int vertical) {
	return select_transform(e, vertical ? 1 : 0);
}

int ed_rotate(struct ed *e, int clockwise) {
	return select_transform(e, clockwise ? 2 : 3);
}
