#include "project.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int project_fail(char *err, int rc, const char *fmt, ...) {
	va_list ap;

	va_start(ap, fmt);
	vsnprintf(err, DOC_ERR, fmt, ap);
	va_end(ap);
	return rc;
}

static void project_color_in(struct doc_color *dc, const struct ttoa_color *c,
                             const char *names) {
	memset(dc, 0, sizeof(*dc));
	dc->c = *c;
	if (c->kind == TTOA_NAMED) {
		snprintf(dc->name, sizeof(dc->name), "%s", names + c->ref);
		dc->c.ref = 0;
	}
}

static int project_meta_in(struct doc *d, const struct ttoap *p) {
	d->npal = p->npal;
	for (int i = 0; i < p->npal; i++)
		project_color_in(&d->pal[i], &p->palette[i], p->names);
	for (int l = 0; l < p->nlayers; l++) {
		snprintf(d->layers[l].name, sizeof(d->layers[l].name), "%s",
		         p->text + p->layers[l].name);
		d->layers[l].flags = p->layers[l].flags;
	}
	for (int k = 0; k < p->nframes; k++) {
		const struct ttoap_frame *fr = &p->frames[k];
		struct doc_frame *df = &d->frames[k];

		df->duration = fr->duration;
		df->npal = df->cap_pal = fr->npal;
		if (!fr->npal)
			continue;
		if (!(df->pal = calloc(fr->npal, sizeof(*df->pal))))
			return -1;
		for (int i = 0; i < fr->npal; i++) {
			const struct ttoa_palchg *c =
			    &p->palchg[fr->pal_first + (uint32_t)i];
			int at = i;

			while (at > 0 && df->pal[at - 1].entry > c->entry) {
				df->pal[at] = df->pal[at - 1];
				at--;
			}
			df->pal[at].entry = c->entry;
			project_color_in(&df->pal[at].color, &c->color, p->names);
		}
	}
	if (p->nanims && doc_reserve_anims(d) < 0)
		return -1;
	d->nanims = p->nanims;
	for (int a = 0; a < p->nanims; a++) {
		snprintf(d->anims[a].name, sizeof(d->anims[a].name), "%s",
		         p->names + p->anims[a].name);
		d->anims[a].loop = p->anims[a].flags & TTOA_LOOP;
		d->anims[a].first = p->anims[a].first;
		d->anims[a].n = p->anims[a].nframes;
	}
	if (p->nramps && doc_reserve_ramps(d) < 0)
		return -1;
	d->nramps = p->nramps;
	for (int r = 0; r < p->nramps; r++) {
		const struct ttoap_ramp *rp = &p->ramps[r];

		snprintf(d->ramps[r].name, sizeof(d->ramps[r].name), "%s",
		         p->text + rp->name);
		d->ramps[r].n = (int)rp->n;
		memcpy(d->ramps[r].entries, p->ramp_entries + rp->first, rp->n);
	}
	if (p->nrefs && !(d->refs = calloc((size_t)p->nrefs, sizeof(*d->refs))))
		return -1;
	d->nrefs = p->nrefs;
	for (int r = 0; r < p->nrefs; r++)
		if (!(d->refs[r] = strdup(p->text + p->refs[r])))
			return -1;
	return 0;
}

static struct tile *project_tile_in(const struct doc *d, const struct ttoap *p,
                                    struct tile **cache, int cell, uint32_t v,
                                    int *oom) {
	uint32_t t = v & TTOAP_CELL_TILE;
	int k = (v & TTOAP_CELL_HFLIP ? 1 : 0) | (v & TTOAP_CELL_VFLIP ? 2 : 0);
	int cx = cell % d->cols * 8, cy = cell / d->cols * 8;
	struct tile **slot = &cache[(size_t)(t - 1) * 4 + (size_t)k], *n;
	uint8_t px[TILE_PX];

	if (!*slot) {
		tile_orient(ttoap_tile(p, t), k, px);
		if (!(*slot = tile_new(px))) {
			*oom = 1;
			return NULL;
		}
	}
	memcpy(px, (*slot)->px, TILE_PX);
	for (int y = 0; y < 8; y++)
		for (int x = 0; x < 8; x++)
			if (cx + x >= d->w || cy + y >= d->h)
				px[y * 8 + x] = 0;
	if (tile_blank(px))
		return NULL;
	if (!memcmp(px, (*slot)->px, TILE_PX))
		return tile_ref(*slot);
	if (!(n = tile_new(px)))
		*oom = 1;
	return n;
}

static int project_cels_in(struct doc *d, const struct ttoap *p) {
	struct tile **cache = NULL;
	int oom = 0;

	if (p->ntiles && !(cache = calloc((size_t)p->ntiles * 4, sizeof(*cache))))
		return -1;
	for (int f = 0; f < p->nframes && !oom; f++)
		for (int l = 0; l < p->nlayers && !oom; l++) {
			const uint32_t *map = ttoap_map(p, f, l);
			struct tile **c;

			if (!map)
				continue;
			c = calloc((size_t)d->ncells, sizeof(*c));
			d->cel[(size_t)f * (size_t)d->nlayers + (size_t)l] = c;
			if (!c) {
				oom = 1;
				break;
			}
			for (int i = 0; i < d->ncells && !oom; i++)
				if (map[i])
					c[i] = project_tile_in(d, p, cache, i, map[i], &oom);
		}
	for (size_t i = 0; cache && i < (size_t)p->ntiles * 4; i++)
		tile_unref(cache[i]);
	free(cache);
	return oom ? -1 : 0;
}

int project_load(const void *buf, size_t len, struct doc **out, char *err) {
	struct ttoap p;
	struct doc *d;

	*out = NULL;
	if (ttoap_open(buf, len, &p) < 0)
		return project_fail(err, -2, "%s", p.err);
	if (doc_alloc(&d, p.width, p.height, p.nlayers, p.nframes) < 0)
		return project_fail(err, -1, "out of memory");
	if (project_meta_in(d, &p) < 0 || project_cels_in(d, &p) < 0) {
		doc_free(d);
		return project_fail(err, -1, "out of memory");
	}
	doc_touch_all(d);
	if (doc_flush(d) < 0) {
		doc_free(d);
		return project_fail(err, -1, "out of memory");
	}
	*out = d;
	return 0;
}

struct project_blob {
	char *b;
	size_t n, cap;
};

static int project_blob_add(struct project_blob *s, const char *str,
                            size_t *off) {
	size_t len = strlen(str) + 1;

	for (size_t i = 0; i < s->n; i += strlen(s->b + i) + 1)
		if (!strcmp(s->b + i, str)) {
			*off = i;
			return 0;
		}
	if (s->n + len > s->cap) {
		size_t cap = s->cap ? s->cap * 2 : 256;
		char *b;

		while (cap < s->n + len)
			cap *= 2;
		if (!(b = realloc(s->b, cap)))
			return -1;
		s->b = b;
		s->cap = cap;
	}
	memcpy(s->b + s->n, str, len);
	*off = s->n;
	s->n += len;
	return 0;
}

struct project_table {
	uint32_t *slot;
	uint32_t cap;
	uint32_t *hash;
	uint32_t n, cap_items;
};

struct project_out {
	struct project_blob names, text;
	struct project_table tt, mt;
	uint8_t *tiles;
	uint8_t *ks;
	uint32_t *maps;
};

static uint32_t project_hash(const void *p, size_t n) {
	const uint8_t *b = p;
	uint32_t h = 2166136261u;

	for (size_t i = 0; i < n; i++)
		h = (h ^ b[i]) * 16777619u;
	return h;
}

static int project_fit(struct project_table *t) {
	uint32_t cap = t->cap ? t->cap : 256, *s;

	if ((t->n + 1) * 2 <= t->cap)
		return 0;
	while ((t->n + 1) * 2 > cap)
		cap *= 2;
	if (!(s = calloc(cap, sizeof(*s))))
		return -1;
	for (uint32_t i = 0; i < t->n; i++) {
		uint32_t j = t->hash[i] & (cap - 1);

		while (s[j])
			j = (j + 1) & (cap - 1);
		s[j] = i + 1;
	}
	free(t->slot);
	t->slot = s;
	t->cap = cap;
	return 0;
}

static int project_more(struct project_table *t, void **items, size_t size,
                        uint8_t **ks) {
	uint32_t cap = t->cap_items ? t->cap_items * 2 : 256;
	void *p;

	if (t->n < t->cap_items)
		return 0;
	if (!(p = realloc(t->hash, cap * sizeof(*t->hash))))
		return -1;
	t->hash = p;
	if (!(p = realloc(*items, cap * size)))
		return -1;
	*items = p;
	if (ks) {
		if (!(p = realloc(*ks, cap)))
			return -1;
		*ks = p;
	}
	t->cap_items = cap;
	return 0;
}

static int project_tile_out(struct project_out *o, const struct tile *t,
                            uint32_t *cell) {
	struct project_table *tt = &o->tt;
	uint8_t v[4][TILE_PX];
	int best = 0;
	uint32_t h, j;

	if (!t) {
		*cell = 0;
		return 0;
	}
	for (int k = 0; k < 4; k++) {
		tile_orient(t->px, k, v[k]);
		if (k && memcmp(v[k], v[best], TILE_PX) < 0)
			best = k;
	}
	h = project_hash(v[best], TILE_PX);
	if (project_fit(tt) < 0)
		return -1;
	for (j = h & (tt->cap - 1); tt->slot[j]; j = (j + 1) & (tt->cap - 1)) {
		uint32_t i = tt->slot[j] - 1, flip;
		uint8_t canon[TILE_PX];

		if (tt->hash[i] != h)
			continue;
		tile_orient(o->tiles + (size_t)i * TILE_PX, o->ks[i], canon);
		if (memcmp(canon, v[best], TILE_PX))
			continue;
		flip = (uint32_t)best ^ o->ks[i];
		*cell = (i + 1) | (flip & 1 ? TTOAP_CELL_HFLIP : 0) |
		        (flip & 2 ? TTOAP_CELL_VFLIP : 0);
		return 0;
	}
	if (project_more(tt, (void **)&o->tiles, TILE_PX, &o->ks) < 0)
		return -1;
	memcpy(o->tiles + (size_t)tt->n * TILE_PX, t->px, TILE_PX);
	o->ks[tt->n] = (uint8_t)best;
	tt->hash[tt->n] = h;
	tt->slot[j] = ++tt->n;
	*cell = tt->n;
	return 0;
}

static int project_map_out(struct project_out *o, int ncells,
                           const uint32_t *cells, uint32_t *idx) {
	struct project_table *mt = &o->mt;
	size_t size = (size_t)ncells * sizeof(*cells);
	uint32_t h, j;
	int any = 0;

	for (int i = 0; i < ncells && !any; i++)
		any = cells[i] != 0;
	if (!any) {
		*idx = 0;
		return 0;
	}
	h = project_hash(cells, size);
	if (project_fit(mt) < 0)
		return -1;
	for (j = h & (mt->cap - 1); mt->slot[j]; j = (j + 1) & (mt->cap - 1)) {
		uint32_t i = mt->slot[j] - 1;

		if (mt->hash[i] == h &&
		    !memcmp(o->maps + (size_t)i * (size_t)ncells, cells, size)) {
			*idx = i + 1;
			return 0;
		}
	}
	if (project_more(mt, (void **)&o->maps, size, NULL) < 0)
		return -1;
	memcpy(o->maps + (size_t)mt->n * (size_t)ncells, cells, size);
	mt->hash[mt->n] = h;
	mt->slot[j] = ++mt->n;
	*idx = mt->n;
	return 0;
}

static int project_color_out(struct project_out *o, const struct doc_color *dc,
                             struct ttoa_color *c) {
	size_t off;

	*c = dc->c;
	if (dc->c.kind != TTOA_NAMED)
		return 0;
	if (project_blob_add(&o->names, dc->name, &off) < 0)
		return -1;
	c->ref = (uint16_t)off;
	return 0;
}

static int project_text_out(struct project_out *o, const char *s,
                            uint32_t *ref) {
	size_t off;

	if (project_blob_add(&o->text, s, &off) < 0)
		return -1;
	*ref = (uint32_t)off;
	return 0;
}

struct project_arrays {
	struct ttoa_color pal[TTOAP_PALETTE_MAX];
	struct ttoap_layer *layers;
	struct ttoa_anim *anims;
	struct ttoap_frame *frames;
	struct ttoa_palchg *palchg;
	uint32_t *cels, *cell;
	struct ttoap_ramp *ramps;
	uint8_t *ramp_entries;
	uint32_t *refs;
	uint32_t npalchg, nramp_entries;
};

static int project_alloc_out(const struct doc *d, struct project_arrays *a) {
	for (int k = 0; k < d->nframes; k++)
		a->npalchg += (uint32_t)d->frames[k].npal;
	for (int r = 0; r < d->nramps; r++)
		a->nramp_entries += (uint32_t)d->ramps[r].n;
	a->layers = calloc((size_t)d->nlayers, sizeof(*a->layers));
	a->anims = calloc((size_t)d->nanims + 1, sizeof(*a->anims));
	a->frames = calloc((size_t)d->nframes, sizeof(*a->frames));
	a->palchg = calloc((size_t)a->npalchg + 1, sizeof(*a->palchg));
	a->cels = calloc((size_t)d->nframes * (size_t)d->nlayers, sizeof(*a->cels));
	a->cell = calloc((size_t)d->ncells, sizeof(*a->cell));
	a->ramps = calloc((size_t)d->nramps + 1, sizeof(*a->ramps));
	a->ramp_entries = calloc((size_t)a->nramp_entries + 1, 1);
	a->refs = calloc((size_t)d->nrefs + 1, sizeof(*a->refs));
	return a->layers && a->anims && a->frames && a->palchg && a->cels &&
	               a->cell && a->ramps && a->ramp_entries && a->refs
	           ? 0
	           : -1;
}

static int project_fill(const struct doc *d, struct project_out *o,
                        struct project_arrays *a) {
	uint32_t pc = 0, re = 0;

	for (int i = 0; i < d->npal; i++)
		if (project_color_out(o, &d->pal[i], &a->pal[i]) < 0)
			return -1;
	for (int l = 0; l < d->nlayers; l++) {
		if (project_text_out(o, d->layers[l].name, &a->layers[l].name) < 0)
			return -1;
		a->layers[l].flags = d->layers[l].flags;
	}
	for (int n = 0; n < d->nanims; n++) {
		size_t off;

		if (project_blob_add(&o->names, d->anims[n].name, &off) < 0)
			return -1;
		a->anims[n] = (struct ttoa_anim){
		    (uint16_t)off, d->anims[n].loop ? TTOA_LOOP : 0,
		    (uint16_t)d->anims[n].first, (uint16_t)d->anims[n].n};
	}
	for (int k = 0; k < d->nframes; k++) {
		const struct doc_frame *df = &d->frames[k];

		a->frames[k] = (struct ttoap_frame){(uint16_t)df->duration,
		                                    (uint16_t)df->npal, pc};
		for (int i = 0; i < df->npal; i++, pc++) {
			a->palchg[pc].entry = (uint16_t)df->pal[i].entry;
			if (project_color_out(o, &df->pal[i].color, &a->palchg[pc].color) <
			    0)
				return -1;
		}
	}
	for (int r = 0; r < d->nramps; r++) {
		if (project_text_out(o, d->ramps[r].name, &a->ramps[r].name) < 0)
			return -1;
		a->ramps[r].first = re;
		a->ramps[r].n = (uint32_t)d->ramps[r].n;
		memcpy(a->ramp_entries + re, d->ramps[r].entries,
		       (size_t)d->ramps[r].n);
		re += (uint32_t)d->ramps[r].n;
	}
	for (int r = 0; r < d->nrefs; r++)
		if (project_text_out(o, d->refs[r], &a->refs[r]) < 0)
			return -1;
	for (int f = 0; f < d->nframes; f++)
		for (int l = 0; l < d->nlayers; l++) {
			struct tile **c = doc_cel(d, f, l);
			uint32_t *idx =
			    &a->cels[(size_t)f * (size_t)d->nlayers + (size_t)l];

			if (!c)
				continue;
			for (int i = 0; i < d->ncells; i++)
				if (project_tile_out(o, c[i], &a->cell[i]) < 0)
					return -1;
			if (project_map_out(o, d->ncells, a->cell, idx) < 0)
				return -1;
		}
	return 0;
}

static void project_out_free(struct project_out *o, struct project_arrays *a) {
	free(o->names.b);
	free(o->text.b);
	free(o->tt.slot);
	free(o->tt.hash);
	free(o->mt.slot);
	free(o->mt.hash);
	free(o->tiles);
	free(o->ks);
	free(o->maps);
	free(a->layers);
	free(a->anims);
	free(a->frames);
	free(a->palchg);
	free(a->cels);
	free(a->cell);
	free(a->ramps);
	free(a->ramp_entries);
	free(a->refs);
	free(a);
}

int project_save(const struct doc *d, void **buf, size_t *len, char *err) {
	struct project_out o = {0};
	struct project_arrays *a = calloc(1, sizeof(*a));
	struct ttoap p = {0};
	size_t size;
	int rc;

	*buf = NULL;
	*len = 0;
	if (!a || project_alloc_out(d, a) < 0 || project_fill(d, &o, a) < 0) {
		rc = project_fail(err, -1, "out of memory");
		goto out;
	}
	p.width = d->w;
	p.height = d->h;
	p.npal = d->npal;
	p.nlayers = d->nlayers;
	p.nanims = d->nanims;
	p.nframes = d->nframes;
	p.nramps = d->nramps;
	p.nrefs = d->nrefs;
	p.npalchg = a->npalchg;
	p.nmaps = o.mt.n;
	p.ntiles = o.tt.n;
	p.nramp_entries = a->nramp_entries;
	p.names_len = o.names.n;
	p.text_len = o.text.n;
	p.palette = a->pal;
	p.layers = a->layers;
	p.anims = a->anims;
	p.frames = a->frames;
	p.palchg = a->palchg;
	p.cels = a->cels;
	p.maps = o.maps;
	p.tiles = o.tiles;
	p.ramps = a->ramps;
	p.ramp_entries = a->ramp_entries;
	p.refs = a->refs;
	p.names = o.names.b;
	p.text = o.text.b;
	if (!(size = ttoap_size(&p))) {
		ttoap_write(&p, NULL, 0);
		rc = project_fail(err, -2, "%s", p.err);
	} else if (!(*buf = malloc(size))) {
		rc = project_fail(err, -1, "out of memory");
	} else if (ttoap_write(&p, *buf, size) < 0) {
		free(*buf);
		*buf = NULL;
		rc = project_fail(err, -2, "%s", p.err);
	} else {
		*len = size;
		rc = 0;
	}
out:
	if (a)
		project_out_free(&o, a);
	return rc;
}

int project_build(const struct doc *d, void **toa, size_t *len, char *err) {
	struct ttoap p;
	void *buf;
	size_t n;
	int rc;

	*toa = NULL;
	*len = 0;
	if ((rc = project_save(d, &buf, &n, err)) < 0)
		return rc;
	if (ttoap_open(buf, n, &p) < 0)
		rc = project_fail(err, -2, "%s", p.err);
	else if (ttoap_build(&p, toa, len, err) < 0)
		rc = -2;
	free(buf);
	return rc;
}
