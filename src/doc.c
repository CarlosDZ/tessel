#include "doc.h"
#include "undo.h"

#include <stdlib.h>
#include <string.h>

static int doc_utf8_len(const unsigned char *s) {
	unsigned c = s[0], cp;
	int n;

	if (c < 0x20 || c == 0x7f)
		return 0;
	if (c < 0x80)
		return 1;
	n = c < 0xc2 ? 0 : c < 0xe0 ? 2 : c < 0xf0 ? 3 : c < 0xf5 ? 4 : 0;
	if (n == 0)
		return 0;
	cp = c & (0x7fu >> n);
	for (int k = 1; k < n; k++) {
		if ((s[k] & 0xc0) != 0x80)
			return 0;
		cp = cp << 6 | (s[k] & 0x3fu);
	}
	if ((n == 3 && cp < 0x800) || (n == 4 && (cp < 0x10000 || cp > 0x10ffff)) ||
	    (cp >= 0xd800 && cp <= 0xdfff) || cp < 0xa0)
		return 0;
	return n;
}

int doc_label_ok(const char *s) {
	size_t i = 0;

	while (s[i]) {
		int n = doc_utf8_len((const unsigned char *)s + i);

		if (!n)
			return 0;
		i += (size_t)n;
	}
	return i >= 1 && i <= DOC_LABEL;
}

int doc_name_ok(const char *s) {
	size_t i;

	for (i = 0; s[i]; i++)
		if (!((s[i] >= 'a' && s[i] <= 'z') || (s[i] >= 'A' && s[i] <= 'Z') ||
		      (s[i] >= '0' && s[i] <= '9') || s[i] == '_' || s[i] == '.' ||
		      s[i] == '-'))
			return 0;
	return i >= 1 && i <= TTOA_NAME_MAX;
}

void doc_color_norm(struct doc_color *c) {
	size_t n = c->c.kind == TTOA_NAMED ? strnlen(c->name, sizeof(c->name)) : 0;

	memset(c->name + n, 0, sizeof(c->name) - n);
	if (c->c.kind == TTOA_NAMED)
		c->c.ref = 0;
}

int doc_color_ok(const struct doc_color *c) {
	if (c->c.reserved)
		return 0;
	switch (c->c.kind) {
	case TTOA_FIXED:
		return c->c.ref == 0;
	case TTOA_TERMINAL:
		return c->c.ref <= 15;
	case TTOA_NAMED:
		return doc_name_ok(c->name);
	}
	return 0;
}

int doc_alloc(struct doc **out, int w, int h, int nlayers, int nframes) {
	struct doc *d;
	size_t cells, slots;

	*out = NULL;
	if (w < 1 || w > TTOA_SIZE_MAX || h < 1 || h > TTOA_SIZE_MAX ||
	    nlayers < 1 || nlayers > TTOAP_LAYERS_MAX || nframes < 1 ||
	    nframes > TTOA_FRAMES_MAX)
		return -2;
	if (!(d = calloc(1, sizeof(*d))))
		return -1;
	d->w = w;
	d->h = h;
	d->cols = (w + 7) / 8;
	d->rows = (h + 7) / 8;
	d->ncells = d->cols * d->rows;
	d->nlayers = d->cap_layers = nlayers;
	d->nframes = d->cap_frames = nframes;
	d->hist.max = DOC_HISTORY;
	cells = (size_t)nframes * (size_t)d->ncells;
	slots = (size_t)nframes * (size_t)nlayers;
	d->layers = calloc((size_t)nlayers, sizeof(*d->layers));
	d->frames = calloc((size_t)nframes, sizeof(*d->frames));
	d->cel = calloc(slots, sizeof(*d->cel));
	d->merged = calloc(cells, sizeof(*d->merged));
	d->orient = calloc(cells, 1);
	d->pend = calloc(cells, 1);
	d->dirty = calloc((size_t)nframes, sizeof(*d->dirty));
	if (!d->layers || !d->frames || !d->cel || !d->merged || !d->orient ||
	    !d->pend || !d->dirty) {
		doc_free(d);
		return -1;
	}
	*out = d;
	return 0;
}

int doc_new(struct doc **out, int w, int h, const struct doc_color *pal,
            int npal, const char *layer) {
	static const struct ttoa_color clear;
	struct doc *d;
	int rc;

	*out = NULL;
	if (npal < 1 || npal > TTOAP_PALETTE_MAX || !doc_label_ok(layer) ||
	    memcmp(&pal[0].c, &clear, sizeof(clear)) != 0)
		return -2;
	for (int i = 1; i < npal; i++)
		if (!doc_color_ok(&pal[i]))
			return -2;
	if ((rc = doc_alloc(&d, w, h, 1, 1)) < 0)
		return rc;
	d->npal = npal;
	memcpy(d->pal, pal, (size_t)npal * sizeof(*pal));
	strcpy(d->layers[0].name, layer);
	*out = d;
	return 0;
}

static void doc_free_cels(struct tile **c, int n) {
	if (!c)
		return;
	for (int i = 0; i < n; i++)
		tile_unref(c[i]);
	free(c);
}

void doc_free(struct doc *d) {
	size_t slots, cells;

	if (!d)
		return;
	if (d->act) {
		act_free(d->act);
		d->act = NULL;
	}
	for (int i = 0; i < d->hist.n; i++)
		act_free(d->hist.acts[i]);
	free(d->hist.acts);
	sel_clear(&d->sel);
	slots = (size_t)d->nframes * (size_t)d->nlayers;
	cells = (size_t)d->nframes * (size_t)d->ncells;
	if (d->cel)
		for (size_t i = 0; i < slots; i++)
			doc_free_cels(d->cel[i], d->ncells);
	if (d->merged)
		for (size_t i = 0; i < cells; i++)
			tclasses_put(&d->classes, d->merged[i]);
	tclasses_free(&d->classes);
	if (d->frames)
		for (int i = 0; i < d->nframes; i++)
			free(d->frames[i].pal);
	for (int i = 0; i < d->nrefs; i++)
		free(d->refs[i]);
	free(d->refs);
	free(d->ramps);
	free(d->anims);
	free(d->frames);
	free(d->layers);
	free(d->cel);
	free(d->merged);
	free(d->orient);
	free(d->pend);
	free(d->pendq);
	free(d->dirty);
	free(d);
}

int doc_get(const struct doc *d, int f, int l, int x, int y) {
	struct tile **c = doc_cel(d, f, l), *t;

	if (x < 0 || y < 0 || x >= d->w || y >= d->h || !c)
		return 0;
	t = c[y / 8 * d->cols + x / 8];
	return t ? t->px[y % 8 * 8 + x % 8] : 0;
}

int doc_pixel(const struct doc *d, int f, int x, int y) {
	size_t i;
	const struct tclass *c;
	int k, lx = x % 8, ly = y % 8;

	if (x < 0 || y < 0 || x >= d->w || y >= d->h)
		return 0;
	i = (size_t)f * (size_t)d->ncells + (size_t)(y / 8 * d->cols + x / 8);
	if (!(c = d->merged[i]))
		return 0;
	k = d->orient[i];
	return c->px[(k & 2 ? 7 - ly : ly) * 8 + (k & 1 ? 7 - lx : lx)];
}

void doc_render(const struct doc *d, int f, struct rect r, uint8_t *out,
                size_t stride) {
	for (int y = 0; y < r.h; y++)
		for (int x = 0; x < r.w; x++)
			out[(size_t)y * stride + (size_t)x] =
			    (uint8_t)doc_pixel(d, f, r.x + x, r.y + y);
}

int doc_tiles(const struct doc *d) { return (int)d->classes.n; }

int doc_editable(const struct doc *d, int l) {
	return l >= 0 && l < d->nlayers &&
	       !(d->layers[l].flags & (DOC_HIDDEN | DOC_LOCKED));
}

void doc_pend(struct doc *d, int f, int cell) {
	size_t i = (size_t)f * (size_t)d->ncells + (size_t)cell;

	if (d->stale || d->pend[i])
		return;
	if (d->npend == d->cap_pend) {
		size_t cap = d->cap_pend ? d->cap_pend * 2 : 256;
		uint32_t *q = realloc(d->pendq, cap * sizeof(*q));

		if (!q) {
			d->stale = 1;
			return;
		}
		d->pendq = q;
		d->cap_pend = cap;
	}
	d->pend[i] = 1;
	d->pendq[d->npend++] = (uint32_t)i;
}

void doc_touch_layer(struct doc *d, int l) {
	for (int f = 0; f < d->nframes; f++) {
		struct tile **c = doc_cel(d, f, l);

		if (c)
			for (int i = 0; i < d->ncells; i++)
				if (c[i])
					doc_pend(d, f, i);
	}
}

void doc_touch_all(struct doc *d) { d->stale = 1; }

static void doc_grow_rect(struct rect *r, int x0, int y0, int x1, int y1) {
	if (r->w == 0) {
		*r = (struct rect){x0, y0, x1 - x0, y1 - y0};
		return;
	}
	if (x0 > r->x)
		x0 = r->x;
	if (y0 > r->y)
		y0 = r->y;
	if (x1 < r->x + r->w)
		x1 = r->x + r->w;
	if (y1 < r->y + r->h)
		y1 = r->y + r->h;
	*r = (struct rect){x0, y0, x1 - x0, y1 - y0};
}

static int doc_merge_cell(struct doc *d, size_t i) {
	int f = (int)(i / (size_t)d->ncells), cell = (int)(i % (size_t)d->ncells);
	int cx = cell % d->cols * 8, cy = cell / d->cols * 8;
	int left = TILE_PX, k = 0, x0 = 8, y0 = 8, x1 = -1, y1 = -1;
	uint8_t m[TILE_PX] = {0}, old[TILE_PX] = {0};
	struct tclass *c = NULL, *oc = d->merged[i];

	for (int l = 0; l < d->nlayers && left; l++) {
		struct tile **cl = doc_cel(d, f, l);
		struct tile *t;

		if (d->layers[l].flags & DOC_HIDDEN || !cl || !(t = cl[cell]))
			continue;
		for (int p = 0; p < TILE_PX; p++)
			if (!m[p] && t->px[p]) {
				m[p] = t->px[p];
				left--;
			}
	}
	for (int y = 0; y < 8; y++)
		for (int x = 0; x < 8; x++)
			if (cx + x >= d->w || cy + y >= d->h)
				m[y * 8 + x] = 0;
	if (!tile_blank(m) && tclasses_get(&d->classes, m, &c, &k) < 0)
		return -1;
	if (oc)
		tile_orient(oc->px, d->orient[i], old);
	for (int y = 0; y < 8; y++)
		for (int x = 0; x < 8; x++)
			if (m[y * 8 + x] != old[y * 8 + x]) {
				x0 = x < x0 ? x : x0;
				y0 = y < y0 ? y : y0;
				x1 = x > x1 ? x : x1;
				y1 = y > y1 ? y : y1;
			}
	if (x1 >= 0)
		doc_grow_rect(&d->dirty[f], cx + x0, cy + y0, cx + x1 + 1, cy + y1 + 1);
	d->merged[i] = c;
	d->orient[i] = (uint8_t)k;
	tclasses_put(&d->classes, oc);
	return 0;
}

int doc_flush(struct doc *d) {
	if (d->stale) {
		size_t cells = (size_t)d->nframes * (size_t)d->ncells;

		for (size_t i = 0; i < cells; i++)
			if (doc_merge_cell(d, i) < 0)
				return -1;
		for (size_t i = 0; i < d->npend; i++)
			d->pend[d->pendq[i]] = 0;
		d->npend = 0;
		d->stale = 0;
		return 0;
	}
	while (d->npend) {
		uint32_t i = d->pendq[d->npend - 1];

		if (doc_merge_cell(d, i) < 0)
			return -1;
		d->pend[i] = 0;
		d->npend--;
	}
	return 0;
}

int doc_take_dirty(struct doc *d, int f, struct rect *r) {
	*r = d->dirty[f];
	d->dirty[f] = (struct rect){0, 0, 0, 0};
	return r->w > 0;
}

int doc_take_pal(struct doc *d, uint8_t *bits) {
	int any = 0;

	for (size_t i = 0; i < sizeof(d->pal_dirty); i++) {
		bits[i] = d->pal_dirty[i];
		any |= bits[i];
		d->pal_dirty[i] = 0;
	}
	return any != 0;
}

void doc_set_tile(struct doc *d, uint32_t cel, uint32_t cell, struct tile *t) {
	struct tile **c = d->cel[cel];

	tile_ref(t);
	tile_unref(c[cell]);
	c[cell] = t;
	doc_pend(d, (int)(cel / (uint32_t)d->nlayers), (int)cell);
}

static int doc_map(struct doc *d, uint32_t cel) {
	if (!d->cel[cel] &&
	    !(d->cel[cel] = calloc((size_t)d->ncells, sizeof(struct tile *))))
		return -1;
	return 0;
}

int doc_put(struct doc *d, int f, int l, int x, int y, int v) {
	uint32_t cel = (uint32_t)f * (uint32_t)d->nlayers + (uint32_t)l;
	int cell = y / 8 * d->cols + x / 8, p = y % 8 * 8 + x % 8;
	struct tile *t;

	if (!d->act)
		return -2;
	if (x < 0 || y < 0 || x >= d->w || y >= d->h)
		return 0;
	if (doc_get(d, f, l, x, y) == v)
		return 0;
	if (doc_map(d, cel) < 0 || act_tile(d, cel, (uint32_t)cell) < 0)
		return -1;
	t = d->cel[cel][cell];
	if (!t || t->refs > 1) {
		struct tile *n = tile_new(t ? t->px : NULL);

		if (!n)
			return -1;
		tile_unref(t);
		d->cel[cel][cell] = t = n;
	}
	t->px[p] = (uint8_t)v;
	doc_pend(d, f, cell);
	return 0;
}

int doc_put_tile(struct doc *d, int f, int l, int cell, const uint8_t *px) {
	uint32_t cel = (uint32_t)f * (uint32_t)d->nlayers + (uint32_t)l;
	struct tile **c = d->cel[cel], *t = NULL;

	if (!d->act)
		return -2;
	if (c && c[cell] ? px && !memcmp(c[cell]->px, px, TILE_PX)
	                 : !px || tile_blank(px))
		return 0;
	if (doc_map(d, cel) < 0 || act_tile(d, cel, (uint32_t)cell) < 0)
		return -1;
	if (px && !tile_blank(px) && !(t = tile_new(px)))
		return -1;
	doc_set_tile(d, cel, (uint32_t)cell, t);
	tile_unref(t);
	return 0;
}

int doc_reserve_layers(struct doc *d, int n) {
	size_t slots = (size_t)d->cap_frames * (size_t)d->cap_layers;
	struct doc_layer *layers;
	struct tile ***cel;
	int cap = d->cap_layers;

	if (n <= cap)
		return 0;
	while (cap < n)
		cap *= 2;
	if (cap > TTOAP_LAYERS_MAX)
		cap = TTOAP_LAYERS_MAX;
	if (!(layers = realloc(d->layers, (size_t)cap * sizeof(*layers))))
		return -1;
	d->layers = layers;
	if (!(cel = realloc(d->cel,
	                    (size_t)d->cap_frames * (size_t)cap * sizeof(*cel))))
		return -1;
	memset(cel + slots, 0,
	       ((size_t)d->cap_frames * (size_t)cap - slots) * sizeof(*cel));
	d->cel = cel;
	d->cap_layers = cap;
	return 0;
}

void doc_insert_layer(struct doc *d, int at, struct stash *s) {
	size_t nl = (size_t)d->nlayers, a = (size_t)at;

	for (int f = d->nframes - 1; f >= 0; f--) {
		struct tile ***src = d->cel + (size_t)f * nl;
		struct tile ***dst = d->cel + (size_t)f * (nl + 1);

		memmove(dst + a + 1, src + a, (nl - a) * sizeof(*src));
		memmove(dst, src, a * sizeof(*src));
		dst[a] = s->cels[f];
		s->cels[f] = NULL;
	}
	memmove(d->layers + a + 1, d->layers + a, (nl - a) * sizeof(*d->layers));
	d->layers[a] = s->layer;
	d->nlayers++;
	s->owned = 0;
	doc_touch_layer(d, at);
}

void doc_remove_layer(struct doc *d, int at, struct stash *s) {
	size_t nl = (size_t)d->nlayers, a = (size_t)at;

	doc_touch_layer(d, at);
	for (int f = 0; f < d->nframes; f++) {
		struct tile ***src = d->cel + (size_t)f * nl;
		struct tile ***dst = d->cel + (size_t)f * (nl - 1);

		s->cels[f] = src[a];
		memmove(dst, src, a * sizeof(*src));
		memmove(dst + a, src + a + 1, (nl - a - 1) * sizeof(*src));
	}
	memset(d->cel + (size_t)d->nframes * (nl - 1), 0,
	       (size_t)d->nframes * sizeof(*d->cel));
	s->layer = d->layers[a];
	memmove(d->layers + a, d->layers + a + 1,
	        (nl - a - 1) * sizeof(*d->layers));
	d->nlayers--;
	s->owned = 1;
}

void doc_move_layer(struct doc *d, int from, int to) {
	size_t nl = (size_t)d->nlayers;
	struct doc_layer l = d->layers[from];

	if (from == to)
		return;
	for (int f = 0; f < d->nframes; f++) {
		struct tile ***row = d->cel + (size_t)f * nl, **c = row[from];

		if (from < to)
			memmove(row + from, row + from + 1,
			        (size_t)(to - from) * sizeof(*row));
		else
			memmove(row + to + 1, row + to, (size_t)(from - to) * sizeof(*row));
		row[to] = c;
	}
	if (from < to)
		memmove(d->layers + from, d->layers + from + 1,
		        (size_t)(to - from) * sizeof(*d->layers));
	else
		memmove(d->layers + to + 1, d->layers + to,
		        (size_t)(from - to) * sizeof(*d->layers));
	d->layers[to] = l;
	doc_touch_layer(d, to);
}

static struct stash *stash_new(const struct doc *d) {
	struct stash *s =
	    calloc(1, sizeof(*s) + (size_t)d->nframes * sizeof(struct tile **));

	if (s) {
		s->nframes = d->nframes;
		s->ncells = d->ncells;
	}
	return s;
}

static int doc_idle(const struct doc *d) { return d->act == NULL; }

static int doc_layer_in(struct doc *d, int at, struct stash *s) {
	if (doc_reserve_layers(d, d->nlayers + 1) < 0) {
		stash_free(s);
		return -1;
	}
	doc_insert_layer(d, at, s);
	if (doc_step(d, OP_LAYER_IN, at, 0, s, NULL) < 0) {
		doc_remove_layer(d, at, s);
		stash_free(s);
		return -1;
	}
	return doc_flush(d);
}

int doc_layer_add(struct doc *d, int at, const char *name) {
	struct stash *s;

	if (!doc_idle(d) || at < 0 || at > d->nlayers ||
	    d->nlayers == TTOAP_LAYERS_MAX || !doc_label_ok(name))
		return -2;
	if (!(s = stash_new(d)))
		return -1;
	strcpy(s->layer.name, name);
	s->owned = 1;
	return doc_layer_in(d, at, s);
}

int doc_layer_dup(struct doc *d, int l, const char *name) {
	struct stash *s;

	if (!doc_idle(d) || l < 0 || l >= d->nlayers ||
	    d->nlayers == TTOAP_LAYERS_MAX || !doc_label_ok(name))
		return -2;
	if (!(s = stash_new(d)))
		return -1;
	s->layer = d->layers[l];
	strcpy(s->layer.name, name);
	s->owned = 1;
	for (int f = 0; f < d->nframes; f++) {
		struct tile **c = doc_cel(d, f, l);

		if (!c)
			continue;
		if (!(s->cels[f] = malloc((size_t)d->ncells * sizeof(*c)))) {
			stash_free(s);
			return -1;
		}
		for (int i = 0; i < d->ncells; i++)
			s->cels[f][i] = tile_ref(c[i]);
	}
	return doc_layer_in(d, l, s);
}

int doc_layer_del(struct doc *d, int l) {
	struct stash *s;

	if (!doc_idle(d) || l < 0 || l >= d->nlayers || d->nlayers == 1)
		return -2;
	if (!(s = stash_new(d)))
		return -1;
	doc_remove_layer(d, l, s);
	if (doc_step(d, OP_LAYER_OUT, l, 0, s, NULL) < 0) {
		doc_insert_layer(d, l, s);
		stash_free(s);
		return -1;
	}
	return doc_flush(d);
}

int doc_layer_move(struct doc *d, int from, int to) {
	if (!doc_idle(d) || from < 0 || from >= d->nlayers || to < 0 ||
	    to >= d->nlayers)
		return -2;
	if (from == to)
		return 0;
	doc_move_layer(d, from, to);
	if (doc_step(d, OP_LAYER_MOVE, from, to, NULL, NULL) < 0) {
		doc_move_layer(d, to, from);
		return -1;
	}
	return doc_flush(d);
}

int doc_layer_name(struct doc *d, int l, const char *name) {
	char *old, *new;

	if (!doc_idle(d) || l < 0 || l >= d->nlayers || !doc_label_ok(name))
		return -2;
	if (!strcmp(d->layers[l].name, name))
		return 0;
	old = strdup(d->layers[l].name);
	new = strdup(name);
	if (!old || !new) {
		free(old);
		free(new);
		return -1;
	}
	strcpy(d->layers[l].name, name);
	if (doc_step(d, OP_LAYER_NAME, l, 0, old, new) < 0) {
		strcpy(d->layers[l].name, old);
		free(old);
		free(new);
		return -1;
	}
	return 0;
}

void doc_ref_put(struct doc *d, int k, char *path) {
	memmove(d->refs + k + 1, d->refs + k,
	        (size_t)(d->nrefs - k) * sizeof(*d->refs));
	d->refs[k] = path;
	d->nrefs++;
}

char *doc_ref_take(struct doc *d, int k) {
	char *path = d->refs[k];

	memmove(d->refs + k, d->refs + k + 1,
	        (size_t)(d->nrefs - k - 1) * sizeof(*d->refs));
	d->nrefs--;
	return path;
}

static int doc_ref_room(struct doc *d) {
	char **p;

	if (d->cap_refs == TTOAP_REFS_MAX)
		return 0;
	if (!(p = realloc(d->refs, TTOAP_REFS_MAX * sizeof(*p))))
		return -1;
	d->refs = p;
	d->cap_refs = TTOAP_REFS_MAX;
	return 0;
}

int doc_ref_find(const struct doc *d, const char *path) {
	for (int k = 0; k < d->nrefs; k++)
		if (!strcmp(d->refs[k], path))
			return k;
	return -1;
}

int doc_ref_add(struct doc *d, const char *path) {
	char *p;
	int k = d->nrefs;

	if (!doc_idle(d) || !path[0] || strlen(path) > TTOAP_TEXT_MAX)
		return -2;
	if (doc_ref_find(d, path) >= 0)
		return doc_ref_find(d, path);
	if (d->nrefs == TTOAP_REFS_MAX)
		return -2;
	if (doc_ref_room(d) < 0 || !(p = strdup(path)))
		return -1;
	doc_ref_put(d, k, p);
	if (doc_step(d, OP_REF_IN, k, 0, NULL, NULL) < 0) {
		free(doc_ref_take(d, k));
		return -1;
	}
	return k;
}

int doc_ref_del(struct doc *d, int k) {
	char *p;

	if (!doc_idle(d) || k < 0 || k >= d->nrefs)
		return -2;
	if (doc_ref_room(d) < 0)
		return -1;
	p = doc_ref_take(d, k);
	if (doc_step(d, OP_REF_OUT, k, 0, p, NULL) < 0) {
		doc_ref_put(d, k, p);
		return -1;
	}
	return 0;
}

int doc_layer_merge(struct doc *d, int l) {
	struct stash *s;

	if (!doc_idle(d) || l < 0 || l + 1 >= d->nlayers ||
	    d->layers[l + 1].flags & DOC_LOCKED)
		return -2;
	if (!(s = stash_new(d)) || doc_begin(d) < 0) {
		free(s);
		return -1;
	}
	for (int f = 0; f < d->nframes; f++) {
		struct tile **up = doc_cel(d, f, l), **down = doc_cel(d, f, l + 1);

		if (!up)
			continue;
		for (int i = 0; i < d->ncells; i++) {
			uint8_t m[TILE_PX];

			if (!up[i])
				continue;
			memcpy(m, up[i]->px, TILE_PX);
			if (down && down[i])
				for (int p = 0; p < TILE_PX; p++)
					if (!m[p])
						m[p] = down[i]->px[p];
			if (doc_put_tile(d, f, l + 1, i, m) < 0) {
				doc_cancel(d);
				free(s);
				return -1;
			}
		}
	}
	act_seal(d);
	doc_remove_layer(d, l, s);
	if (act_op(d, OP_LAYER_OUT, l, 0, s, NULL) < 0) {
		doc_insert_layer(d, l, s);
		stash_free(s);
		doc_cancel(d);
		return -1;
	}
	doc_end(d);
	return doc_flush(d);
}

int doc_layer_flags(struct doc *d, int l, unsigned flags) {
	unsigned old = d->layers[l].flags;

	d->layers[l].flags = flags & (DOC_HIDDEN | DOC_LOCKED);
	if ((old ^ flags) & DOC_HIDDEN)
		doc_touch_layer(d, l);
	return doc_flush(d);
}

int doc_pal_set(struct doc *d, int entry, const struct doc_color *c) {
	struct doc_color *old, *new;

	if (!doc_idle(d) || entry < 1 || entry >= d->npal || !doc_color_ok(c))
		return -2;
	if (doc_color_same(&d->pal[entry], c))
		return 0;
	old = malloc(sizeof(*old));
	new = malloc(sizeof(*new));
	if (!old || !new || doc_begin(d) < 0) {
		free(old);
		free(new);
		return -1;
	}
	*old = d->pal[entry];
	*new = *c;
	doc_color_norm(new);
	if (act_op(d, OP_PAL, entry, 0, old, new) < 0) {
		free(old);
		free(new);
		doc_cancel(d);
		return -1;
	}
	d->pal[entry] = *new;
	d->pal_dirty[entry / 8] |= (uint8_t)(1u << entry % 8);
	if (doc_frame_ripple(d, old, new) < 0) {
		doc_cancel(d);
		return -1;
	}
	return doc_end(d);
}

int doc_pal_add(struct doc *d, const struct doc_color *c) {
	struct doc_color *new;
	int e = d->npal;

	if (!doc_idle(d) || d->npal == TTOAP_PALETTE_MAX || !doc_color_ok(c))
		return -2;
	if (!(new = malloc(sizeof(*new))))
		return -1;
	*new = *c;
	doc_color_norm(new);
	d->pal[e] = *new;
	d->npal++;
	d->pal_dirty[e / 8] |= (uint8_t)(1u << e % 8);
	if (doc_step(d, OP_NPAL, e, 0, new, NULL) < 0) {
		d->npal--;
		memset(&d->pal[e], 0, sizeof(d->pal[e]));
		free(new);
		return -1;
	}
	return e;
}

struct flt *flt_new(int w, int h) {
	struct flt *f = calloc(1, sizeof(*f) + (size_t)w * (size_t)h);

	if (!f)
		return NULL;
	f->refs = 1;
	f->w = w;
	f->h = h;
	return f;
}

void snap_unref(struct snap *s) {
	if (!s || --s->refs)
		return;
	for (int i = 0; i < s->n; i++)
		tile_unref(s->t[i]);
	free(s);
}

struct mask *mask_new(int w, int h) {
	struct mask *m = calloc(1, sizeof(*m) + (size_t)w * (size_t)h);

	if (!m)
		return NULL;
	m->refs = 1;
	m->w = w;
	m->h = h;
	return m;
}

void mask_unref(struct mask *m) {
	if (m && !--m->refs)
		free(m);
}

void flt_unref(struct flt *f) {
	if (!f || --f->refs)
		return;
	snap_unref(f->base);
	mask_unref(f->srcmask);
	free(f);
}

void sel_copy(struct doc_sel *dst, const struct doc_sel *src) {
	*dst = *src;
	if (dst->flt)
		dst->flt->refs++;
	if (dst->mask)
		dst->mask->refs++;
}

void sel_clear(struct doc_sel *s) {
	flt_unref(s->flt);
	mask_unref(s->mask);
	memset(s, 0, sizeof(*s));
}

int doc_sel_has(const struct doc_sel *s, int x, int y) {
	int lx = x - s->r.x, ly = y - s->r.y;

	return s->on && lx >= 0 && ly >= 0 && lx < s->r.w && ly < s->r.h &&
	       (!s->mask || s->mask->m[ly * s->r.w + lx]);
}

int doc_sel_set(struct doc *d, const struct doc_sel *s) {
	struct doc_sel *old, *new;

	if (!d->act)
		return -2;
	if (d->sel.on == s->on && d->sel.flt == s->flt && d->sel.mask == s->mask &&
	    d->sel.r.x == s->r.x && d->sel.r.y == s->r.y && d->sel.r.w == s->r.w &&
	    d->sel.r.h == s->r.h)
		return 0;
	old = malloc(sizeof(*old));
	new = malloc(sizeof(*new));
	if (!old || !new) {
		free(old);
		free(new);
		return -1;
	}
	sel_copy(old, &d->sel);
	sel_copy(new, s);
	if (act_op(d, OP_SEL, 0, 0, old, new) < 0) {
		sel_clear(old);
		sel_clear(new);
		free(old);
		free(new);
		return -1;
	}
	sel_clear(&d->sel);
	sel_copy(&d->sel, s);
	return 0;
}
