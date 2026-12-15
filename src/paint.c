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
	e->tg = NULL;
	e->tg_of = NULL;
	e->ntg = e->cap_tg = 0;
}

int paint_plot(struct ed *e, int x, int y, int v) {
	struct doc *d = e->doc;
	const struct tgroup *g;
	int g_at;

	if (x < 0 || y < 0 || x >= d->w || y >= d->h || !sel_inside(d, x, y))
		return 0;
	if (!e->tilemode)
		return doc_put(d, e->frame, e->layer, x, y, v);
	if (paint_group(e, e->frame, y / 8 * d->cols + x / 8, &g_at) < 0)
		return -1;
	if (g_at < 0)
		return doc_put(d, e->frame, e->layer, x, y, v);
	g = &e->tg[g_at];
	for (int k = 0; k < g->n; k++) {
		const struct tmember *m = &g->m[k];
		int lx = m->r & 1 ? 7 - x % 8 : x % 8;
		int ly = m->r & 2 ? 7 - y % 8 : y % 8;

		if (doc_put(d, m->frame, e->layer, m->cell % d->cols * 8 + lx,
		            m->cell / d->cols * 8 + ly, v) < 0)
			return -1;
	}
	return 0;
}

int paint_stamp(struct ed *e, int x, int y, int v) {
	int n = e->size, o = (n - 1) / 2;

	for (int j = 0; j < n; j++)
		for (int i = 0; i < n; i++) {
			int dx = 2 * i - (n - 1), dy = 2 * j - (n - 1);

			if (e->round && n > 2 && dx * dx + dy * dy >= n * n - 1)
				continue;
			if (paint_plot(e, x - o + i, y - o + j, v) < 0)
				return -1;
		}
	return 0;
}

int paint_line(struct ed *e, int x0, int y0, int x1, int y1, int v, int skip) {
	int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
	int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
	int err = dx + dy;

	for (;;) {
		int e2;

		if (!skip && paint_stamp(e, x0, y0, v) < 0)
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
				if (paint_plot(e, x, y, v) < 0)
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
				if (paint_plot(e, x, o.top + r, v) < 0) {
					o.failed = 1;
					break;
				}
		free(o.minx);
		free(o.maxx);
	}
	return o.failed ? -1 : 0;
}

int paint_fill(struct ed *e, int x, int y, int v) {
	struct doc *d = e->doc;
	int target = doc_get(d, e->frame, e->layer, x, y), n = 0;
	size_t cap = 256, size = (size_t)d->w * (size_t)d->h;
	uint8_t *seen;
	int *stack;

	if (x < 0 || y < 0 || x >= d->w || y >= d->h || target == v ||
	    !sel_inside(d, x, y))
		return 0;
	seen = calloc(size, 1);
	stack = malloc(cap * 2 * sizeof(*stack));
	if (!seen || !stack) {
		free(seen);
		free(stack);
		return -1;
	}
	stack[n++] = x;
	stack[n++] = y;
	seen[(size_t)y * (size_t)d->w + (size_t)x] = 1;
	while (n) {
		int py = stack[--n], px = stack[--n];
		static const int step[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};

		for (int k = 0; k < 4; k++) {
			int qx = px + step[k][0], qy = py + step[k][1];
			size_t i = (size_t)qy * (size_t)d->w + (size_t)qx;

			if (qx < 0 || qy < 0 || qx >= d->w || qy >= d->h || seen[i] ||
			    doc_get(d, e->frame, e->layer, qx, qy) != target ||
			    !sel_inside(d, qx, qy))
				continue;
			seen[i] = 1;
			if ((size_t)n + 2 > cap * 2) {
				int *s = realloc(stack, cap * 4 * sizeof(*stack));

				if (!s) {
					free(seen);
					free(stack);
					return -1;
				}
				stack = s;
				cap *= 2;
			}
			stack[n++] = qx;
			stack[n++] = qy;
		}
	}
	free(stack);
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
