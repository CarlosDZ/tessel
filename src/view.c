#include <stdlib.h>
#include <string.h>

#include "view.h"

void view_init(struct view *v) { memset(v, 0, sizeof(*v)); }

void view_free(struct view *v) {
	free(v->id);
	free(v->k);
	free(v->px);
	free(v->zone);
	memset(v, 0, sizeof(*v));
}

void view_reset(struct view *v) { v->w = v->h = 0; }

static int view_size(struct view *v, int w, int h) {
	int cols = (w + 7) / 8, rows = (h + 7) / 8;
	size_t cells = (size_t)cols * (size_t)rows;
	uint32_t *id = calloc(cells, sizeof(*id));
	uint8_t *k = calloc(cells, 1), *px = calloc((size_t)w * (size_t)h, 1);

	if (!id || !k || !px) {
		free(id);
		free(k);
		free(px);
		return -1;
	}
	free(v->id);
	free(v->k);
	free(v->px);
	v->id = id;
	v->k = k;
	v->px = px;
	v->w = w;
	v->h = h;
	v->cols = cols;
	v->rows = rows;
	memset(v->pal, 0, sizeof(v->pal));
	v->fresh = 1;
	return 0;
}

static struct rect view_cell(struct view *v, const struct doc *d, int f,
                             int cell) {
	size_t i = (size_t)f * (size_t)d->ncells + (size_t)cell;
	const struct tclass *c = d->merged[i];
	uint32_t id = c ? c->id : 0;
	uint8_t k = c ? d->orient[i] : 0, px[TILE_PX];
	int cx = cell % v->cols * 8, cy = cell / v->cols * 8;
	int x0 = 8, y0 = 8, x1 = -1, y1 = -1;

	if (v->id[cell] == id && v->k[cell] == k)
		return (struct rect){0, 0, 0, 0};
	if (c)
		tile_orient(c->px, k, px);
	else
		memset(px, 0, sizeof(px));
	for (int y = 0; y < 8 && cy + y < v->h; y++)
		for (int x = 0; x < 8 && cx + x < v->w; x++) {
			uint8_t *s =
			    &v->px[(size_t)(cy + y) * (size_t)v->w + (size_t)(cx + x)];

			if (*s == px[y * 8 + x])
				continue;
			*s = px[y * 8 + x];
			x0 = x < x0 ? x : x0;
			y0 = y < y0 ? y : y0;
			x1 = x > x1 ? x : x1;
			y1 = y > y1 ? y : y1;
		}
	v->id[cell] = id;
	v->k[cell] = k;
	if (x1 < 0)
		return (struct rect){0, 0, 0, 0};
	return (struct rect){cx + x0, cy + y0, x1 - x0 + 1, y1 - y0 + 1};
}

static struct rect view_union(struct rect a, struct rect b) {
	int x0 = a.x < b.x ? a.x : b.x, y0 = a.y < b.y ? a.y : b.y;
	int x1 = a.x + a.w > b.x + b.w ? a.x + a.w : b.x + b.w;
	int y1 = a.y + a.h > b.y + b.h ? a.y + a.h : b.y + b.h;

	return (struct rect){x0, y0, x1 - x0, y1 - y0};
}

static int view_zone(struct view *v, struct rect r) {
	for (int i = 0; i < v->nzone; i++) {
		struct rect *z = &v->zone[i];

		if (z->x == r.x && z->w == r.w && z->y + z->h == r.y &&
		    (size_t)z->w * (size_t)(z->h + r.h) <= VIEW_ZONE_PX) {
			z->h += r.h;
			return 0;
		}
	}
	if (v->nzone == v->cap_zone) {
		int cap = v->cap_zone ? v->cap_zone * 2 : 64;
		struct rect *n = realloc(v->zone, (size_t)cap * sizeof(*n));

		if (!n)
			return -1;
		v->zone = n;
		v->cap_zone = cap;
	}
	v->zone[v->nzone++] = r;
	return 0;
}

static void view_palette(struct view *v, const struct doc *d, int f,
                         const struct theme *other) {
	struct doc_color pal[TTOAP_PALETTE_MAX];

	memset(pal, 0, sizeof(pal));
	doc_frame_palette(d, f, pal);
	memset(v->pal_dirty, 0, sizeof(v->pal_dirty));
	for (int i = 0; i < TTOAP_PALETTE_MAX; i++) {
		if (other) {
			uint32_t argb = theme_resolve(other, &pal[i]);

			memset(&pal[i], 0, sizeof(pal[i]));
			pal[i].c.kind = TTOA_FIXED;
			pal[i].c.alpha = (uint8_t)(argb >> 24);
			pal[i].c.r = (uint8_t)(argb >> 16);
			pal[i].c.g = (uint8_t)(argb >> 8);
			pal[i].c.b = (uint8_t)argb;
		}
		if (doc_color_same(&v->pal[i], &pal[i]))
			continue;
		v->pal[i] = pal[i];
		v->pal_dirty[i / 8] |= (uint8_t)(1u << i % 8);
	}
}

int view_update(struct view *v, const struct doc *d, int f,
                const struct theme *other) {
	if ((d->w != v->w || d->h != v->h) && view_size(v, d->w, d->h) < 0)
		return -1;
	v->nzone = 0;
	for (int r = 0; r < v->rows; r++) {
		struct rect run = {0, 0, 0, 0};

		for (int c = 0; c <= v->cols; c++) {
			struct rect b = {0, 0, 0, 0};

			if (c < v->cols)
				b = view_cell(v, d, f, r * v->cols + c);
			if (b.w) {
				run = run.w ? view_union(run, b) : b;
				continue;
			}
			if (run.w && view_zone(v, run) < 0) {
				view_reset(v);
				return -1;
			}
			run.w = 0;
		}
	}
	view_palette(v, d, f, other);
	return 0;
}

int view_pal_changed(const struct view *v, int entry) {
	return v->pal_dirty[entry / 8] >> entry % 8 & 1;
}
