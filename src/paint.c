#include "tool.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static int paint_group(struct ed *e, int f, int cell, int *out) {
	struct doc *d = e->doc;
	size_t n = (size_t)d->nframes * (size_t)d->ncells;
	size_t i = (size_t)f * (size_t)d->ncells + (size_t)cell;
	struct tclass *c;
	struct tgroup *g;
	int o;

	if (!e->tg_of && !(e->tg_of = calloc(n, sizeof(*e->tg_of))))
		return -1;
	if (e->tg_of[i]) {
		*out = e->tg_of[i] > 0 ? e->tg_of[i] - 1 : -1;
		return 0;
	}
	if (doc_flush(d) < 0)
		return -1;
	if (!(c = d->merged[i])) {
		e->tg_of[i] = -1;
		*out = -1;
		return 0;
	}
	if (e->ntg == e->cap_tg) {
		int cap = e->cap_tg ? e->cap_tg * 2 : 8;
		struct tgroup *tg = realloc(e->tg, (size_t)cap * sizeof(*tg));

		if (!tg)
			return -1;
		e->tg = tg;
		e->cap_tg = cap;
	}
	g = &e->tg[e->ntg];
	memset(g, 0, sizeof(*g));
	o = d->orient[i];
	for (size_t j = 0; j < n; j++) {
		if (d->merged[j] != c)
			continue;
		if (g->n == g->cap) {
			int cap = g->cap ? g->cap * 2 : 8;
			struct tmember *m = realloc(g->m, (size_t)cap * sizeof(*m));

			if (!m) {
				free(g->m);
				return -1;
			}
			g->m = m;
			g->cap = cap;
		}
		g->m[g->n++] =
		    (struct tmember){(int)(j / (size_t)d->ncells),
		                     (int)(j % (size_t)d->ncells), d->orient[j] ^ o};
		e->tg_of[j] = e->ntg + 1;
	}
	*out = e->ntg++;
	return 0;
}

void paint_end(struct ed *e) {
	for (int i = 0; i < e->ntg; i++)
		free(e->tg[i].m);
	free(e->tg);
	free(e->tg_of);
	free(e->touched);
	free(e->jr[0].e);
	free(e->jr[1].e);
	e->tg = NULL;
	e->tg_of = NULL;
	e->touched = NULL;
	memset(e->jr, 0, sizeof(e->jr));
	e->ntg = e->cap_tg = 0;
	e->pp = e->jrec = 0;
}

static int paint_put(struct ed *e, int f, int x, int y, int v) {
	struct doc *d = e->doc;
	int old = doc_get(d, f, e->layer, x, y);

	if (e->touched && f == e->frame)
		e->touched[(size_t)y * (size_t)d->w + (size_t)x] = 1;
	if (old == v)
		return 0;
	if (e->jrec) {
		struct journal *j = &e->jr[e->jcur];

		if (j->n == j->cap) {
			int cap = j->cap ? j->cap * 2 : 16;
			struct jentry *n = realloc(j->e, (size_t)cap * sizeof(*n));

			if (!n)
				return -1;
			j->e = n;
			j->cap = cap;
		}
		j->e[j->n++] = (struct jentry){f, x, y, old};
	}
	return doc_put(d, f, e->layer, x, y, v);
}

int paint_plot(struct ed *e, int x, int y, int v) {
	struct doc *d = e->doc;
	const struct tgroup *g;
	int g_at;

	if (x < 0 || y < 0 || x >= d->w || y >= d->h || !sel_inside(d, x, y))
		return 0;
	if (!e->tilemode)
		return paint_put(e, e->frame, x, y, v);
	if (paint_group(e, e->frame, y / 8 * d->cols + x / 8, &g_at) < 0)
		return -1;
	if (g_at < 0)
		return paint_put(e, e->frame, x, y, v);
	g = &e->tg[g_at];
	for (int k = 0; k < g->n; k++) {
		const struct tmember *m = &g->m[k];
		int lx = m->r & 1 ? 7 - x % 8 : x % 8;
		int ly = m->r & 2 ? 7 - y % 8 : y % 8;

		if (paint_put(e, m->frame, m->cell % d->cols * 8 + lx,
		              m->cell / d->cols * 8 + ly, v) < 0)
			return -1;
	}
	return 0;
}

static int paint_dither_on(const struct ed *e, int x, int y) {
	static const uint8_t bayer2[4] = {0, 2, 3, 1};
	static const uint8_t bayer4[16] = {0, 8,  2, 10, 12, 4, 14, 6,
	                                   3, 11, 1, 9,  15, 7, 13, 5};
	int n = e->pattern == 2 ? 2 : 4;
	int level = (n * n * e->dots + 15) / 16;

	if (n == 2)
		return bayer2[y % 2 * 2 + x % 2] < level;
	return bayer4[y % 4 * 4 + x % 4] < level;
}

static int paint_ink(struct ed *e, int x, int y, int v) {
	struct doc *d = e->doc;

	if (x < 0 || y < 0 || x >= d->w || y >= d->h)
		return 0;
	if (e->tool == TOOL_DITHER && !paint_dither_on(e, x, y)) {
		v = e->alt;
	} else if (e->tool == TOOL_SHADE) {
		int k;

		if (e->touched[(size_t)y * (size_t)d->w + (size_t)x])
			return 0;
		k = doc_ramp_find(d, e->ramp, doc_get(d, e->frame, e->layer, x, y));
		if (k < 0 || k + e->shade < 0 || k + e->shade >= d->ramps[e->ramp].n)
			return 0;
		v = d->ramps[e->ramp].entries[k + e->shade];
	}
	return paint_plot(e, x, y, v);
}

int paint_point(struct ed *e, int x, int y, int v) {
	int xs[2] = {x, e->sym_x2 - 1 - x}, ys[2] = {y, e->sym_y2 - 1 - y};
	int nx = e->sym & SYM_X && xs[1] != x ? 2 : 1;
	int ny = e->sym & SYM_Y && ys[1] != y ? 2 : 1;

	for (int j = 0; j < ny; j++)
		for (int i = 0; i < nx; i++)
			if (paint_ink(e, xs[i], ys[j], v) < 0)
				return -1;
	return 0;
}

static int paint_walk(struct ed *e, int x0, int y0, int x1, int y1, int v,
                      int skip, int (*fn)(struct ed *, int, int, int)) {
	int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
	int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
	int err = dx + dy;

	for (;;) {
		int e2;

		if (!skip && fn(e, x0, y0, v) < 0)
			return -1;
		skip = 0;
		if (x0 == x1 && y0 == y1)
			return 0;
		e2 = 2 * err;
		if (e2 >= dy) {
			err += dy;
			x0 += sx;
		}
		if (e2 <= dx) {
			err += dx;
			y0 += sy;
		}
	}
}

static int paint_div(int a, int b) {
	return a >= 0 ? (2 * a + b) / (2 * b) : -((-2 * a + b) / (2 * b));
}

static void paint_nib(int vx, int vy, int n, uint8_t *tip, int *ox, int *oy) {
	int m = n - 1, o = m / 2, ex, ey, x, y;
	int dx, dy, sx, sy, err;

	if (abs(vx) >= abs(vy)) {
		ex = vx < 0 ? -m : m;
		ey = paint_div(m * vy, abs(vx));
	} else {
		ey = vy < 0 ? -m : m;
		ex = paint_div(m * vx, abs(vy));
	}
	x = -paint_div(ex * o, m);
	y = -paint_div(ey * o, m);
	*ox = -(ex < 0 ? x + ex : x);
	*oy = -(ey < 0 ? y + ey : y);
	x += *ox;
	y += *oy;
	dx = abs(ex);
	dy = -abs(ey);
	sx = ex > 0 ? 1 : -1;
	sy = ey > 0 ? 1 : -1;
	err = dx + dy;
	for (int k = 0; k <= dx - dy; k++) {
		int e2 = 2 * err;

		tip[y * n + x] = 1;
		if (x == (ex < 0 ? 0 : dx) && y == (ey < 0 ? 0 : -dy))
			break;
		if (e2 >= dy) {
			err += dy;
			x += sx;
		}
		if (e2 <= dx) {
			err += dx;
			y += sy;
		}
	}
}

int paint_tip(enum brush brush, int n, int vx, int vy, uint8_t *tip, int *ox,
              int *oy) {
	n = n < 1 ? 1 : n > BRUSH_MAX ? BRUSH_MAX : n;
	memset(tip, 0, (size_t)n * (size_t)n);
	*ox = *oy = (n - 1) / 2;
	if (brush == BRUSH_FLAT && n > 1 && (vx || vy)) {
		paint_nib(vx, vy, n, tip, ox, oy);
		return n;
	}
	for (int j = 0; j < n; j++)
		for (int i = 0; i < n; i++) {
			int dx = 2 * i - (n - 1), dy = 2 * j - (n - 1);

			tip[j * n + i] = !(brush == BRUSH_ROUND && n > 2 &&
			                   dx * dx + dy * dy >= n * n - 1);
		}
	return n;
}

int paint_stamp(struct ed *e, int x, int y, int v) {
	uint8_t tip[BRUSH_MAX * BRUSH_MAX];
	int ox, oy,
	    n = paint_tip(e->brush, e->dab, e->nib_x, e->nib_y, tip, &ox, &oy);

	for (int j = 0; j < n; j++)
		for (int i = 0; i < n; i++)
			if (tip[j * n + i] && paint_point(e, x - ox + i, y - oy + j, v) < 0)
				return -1;
	return 0;
}

static int paint_restore(struct ed *e, const struct journal *j) {
	struct doc *d = e->doc;

	for (int i = j->n - 1; i >= 0; i--) {
		const struct jentry *p = &j->e[i];

		if (doc_put(d, p->frame, e->layer, p->x, p->y, p->old) < 0)
			return -1;
		if (e->touched && p->frame == e->frame)
			e->touched[(size_t)p->y * (size_t)d->w + (size_t)p->x] = 0;
	}
	return 0;
}

int paint_dab(struct ed *e, int x, int y, int v) {
	int rc;

	if (!e->pp)
		return paint_stamp(e, x, y, v);
	if (e->pp_n == 2 &&
	    abs(e->pp_ax - e->pp_bx) + abs(e->pp_ay - e->pp_by) == 1 &&
	    abs(x - e->pp_bx) + abs(y - e->pp_by) == 1 && x != e->pp_ax &&
	    y != e->pp_ay) {
		if (paint_restore(e, &e->jr[e->jcur]) < 0)
			return -1;
	} else {
		e->pp_ax = e->pp_bx;
		e->pp_ay = e->pp_by;
		if (e->pp_n < 2)
			e->pp_n++;
	}
	e->pp_bx = x;
	e->pp_by = y;
	e->jcur ^= 1;
	e->jr[e->jcur].n = 0;
	e->jrec = 1;
	rc = paint_stamp(e, x, y, v);
	e->jrec = 0;
	return rc;
}

int paint_line(struct ed *e, int x0, int y0, int x1, int y1, int v, int skip) {
	return paint_walk(e, x0, y0, x1, y1, v, skip, paint_dab);
}

int paint_rect(struct ed *e, int x0, int y0, int x1, int y1, int v) {
	int t;

	if (x0 > x1) {
		t = x0;
		x0 = x1;
		x1 = t;
	}
	if (y0 > y1) {
		t = y0;
		y0 = y1;
		y1 = t;
	}
	if (e->filled) {
		for (int y = y0; y <= y1; y++)
			for (int x = x0; x <= x1; x++)
				if (paint_point(e, x, y, v) < 0)
					return -1;
		return 0;
	}
	if (paint_line(e, x0, y0, x1, y0, v, 0) < 0 ||
	    paint_line(e, x1, y0, x1, y1, v, 0) < 0 ||
	    paint_line(e, x1, y1, x0, y1, v, 0) < 0 ||
	    paint_line(e, x0, y1, x0, y0, v, 0) < 0)
		return -1;
	return 0;
}

struct paint_oval {
	struct ed *e;
	int v, top, rows, failed;
	int *minx, *maxx;
};

static void paint_oval_point(struct paint_oval *o, int64_t x, int64_t y) {
	if (o->failed)
		return;
	if (o->minx) {
		int r = (int)(y - o->top);

		if (r < 0 || r >= o->rows)
			return;
		if (x < o->minx[r])
			o->minx[r] = (int)x;
		if (x > o->maxx[r])
			o->maxx[r] = (int)x;
		return;
	}
	if (paint_stamp(o->e, (int)x, (int)y, o->v) < 0)
		o->failed = 1;
}

int paint_ellipse(struct ed *e, int x0, int y0, int x1, int y1, int v) {
	int64_t a = llabs((int64_t)x1 - x0), b = llabs((int64_t)y1 - y0);
	int64_t b1 = b & 1;
	int64_t dx = 4 * (1 - a) * b * b, dy = 4 * (b1 + 1) * a * a;
	int64_t err = dx + dy + b1 * a * a, e2;
	int64_t lx, rx, ty, by;
	struct paint_oval o = {e, v, y0 < y1 ? y0 : y1, (int)b + 1, 0, NULL, NULL};

	if (e->filled) {
		o.minx = malloc((size_t)o.rows * sizeof(int));
		o.maxx = malloc((size_t)o.rows * sizeof(int));
		if (!o.minx || !o.maxx) {
			free(o.minx);
			free(o.maxx);
			return -1;
		}
		for (int r = 0; r < o.rows; r++) {
			o.minx[r] = INT32_MAX;
			o.maxx[r] = INT32_MIN;
		}
	}
	lx = x0 < x1 ? x0 : x1;
	rx = lx + a;
	ty = o.top + (b + 1) / 2;
	by = ty - b1;
	a = 8 * a * a;
	b1 = 8 * b * b;
	do {
		paint_oval_point(&o, rx, ty);
		paint_oval_point(&o, lx, ty);
		paint_oval_point(&o, lx, by);
		paint_oval_point(&o, rx, by);
		e2 = 2 * err;
		if (e2 <= dy) {
			ty++;
			by--;
			err += dy += a;
		}
		if (e2 >= dx || 2 * err > dy) {
			lx++;
			rx--;
			err += dx += b1;
		}
	} while (lx <= rx);
	while (ty - by <= b) {
		paint_oval_point(&o, lx - 1, ty);
		paint_oval_point(&o, rx + 1, ty++);
		paint_oval_point(&o, lx - 1, by);
		paint_oval_point(&o, rx + 1, by--);
	}
	if (o.minx) {
		for (int r = 0; r < o.rows && !o.failed; r++)
			for (int x = o.minx[r]; x <= o.maxx[r]; x++)
				if (paint_point(e, x, o.top + r, v) < 0) {
					o.failed = 1;
					break;
				}
		free(o.minx);
		free(o.maxx);
	}
	return o.failed ? -1 : 0;
}

uint8_t *paint_region(struct ed *e, int x, int y, int clip) {
	static const int step[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
	struct doc *d = e->doc;
	int target = doc_get(d, e->frame, e->layer, x, y);
	size_t n = 0, cap = 256;
	uint8_t *seen = calloc((size_t)d->w * (size_t)d->h, 1);
	int *stack = malloc(cap * 2 * sizeof(*stack));

	if (!seen || !stack) {
		free(seen);
		free(stack);
		return NULL;
	}
	stack[n++] = x;
	stack[n++] = y;
	seen[(size_t)y * (size_t)d->w + (size_t)x] = 1;
	while (n) {
		int py = stack[--n], px = stack[--n];

		for (int k = 0; k < 4; k++) {
			int qx = px + step[k][0], qy = py + step[k][1];
			size_t i = (size_t)qy * (size_t)d->w + (size_t)qx;

			if (qx < 0 || qy < 0 || qx >= d->w || qy >= d->h || seen[i] ||
			    doc_get(d, e->frame, e->layer, qx, qy) != target ||
			    (clip && !sel_inside(d, qx, qy)))
				continue;
			seen[i] = 1;
			if (n + 2 > cap * 2) {
				int *t = realloc(stack, cap * 4 * sizeof(*stack));

				if (!t) {
					free(seen);
					free(stack);
					return NULL;
				}
				stack = t;
				cap *= 2;
			}
			stack[n++] = qx;
			stack[n++] = qy;
		}
	}
	free(stack);
	return seen;
}

int paint_fill(struct ed *e, int x, int y, int v) {
	struct doc *d = e->doc;
	uint8_t *seen;

	if (x < 0 || y < 0 || x >= d->w || y >= d->h ||
	    doc_get(d, e->frame, e->layer, x, y) == v || !sel_inside(d, x, y))
		return 0;
	if (!(seen = paint_region(e, x, y, 1)))
		return -1;
	for (int qy = 0; qy < d->h; qy++)
		for (int qx = 0; qx < d->w; qx++)
			if (seen[(size_t)qy * (size_t)d->w + (size_t)qx] &&
			    paint_plot(e, qx, qy, v) < 0) {
				free(seen);
				return -1;
			}
	free(seen);
	return 0;
}

int paint_replace(struct ed *e, int from, int to) {
	struct doc *d = e->doc;

	for (int f = 0; f < d->nframes; f++)
		for (int l = 0; l < d->nlayers; l++) {
			struct tile **c = doc_cel(d, f, l);

			if (!c || d->layers[l].flags & DOC_LOCKED)
				continue;
			for (int i = 0; i < d->ncells; i++) {
				uint8_t px[TILE_PX];
				int hit = 0;

				if (!c[i])
					continue;
				for (int p = 0; p < TILE_PX; p++) {
					px[p] = c[i]->px[p] == from ? (uint8_t)to : c[i]->px[p];
					hit |= c[i]->px[p] == from;
				}
				if (hit && doc_put_tile(d, f, l, i, px) < 0)
					return -1;
				c = doc_cel(d, f, l);
			}
		}
	return 0;
}
