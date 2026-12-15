#include "doc.h"
#include "undo.h"

#include <stdlib.h>
#include <string.h>

int doc_reserve_frames(struct doc *d, int n) {
	size_t oc = (size_t)d->cap_frames, nc, nl = (size_t)d->cap_layers;
	size_t ncl = (size_t)d->ncells;
	int cap = d->cap_frames;
	void *p;

	if (n <= cap)
		return 0;
	if (n > TTOA_FRAMES_MAX)
		return -2;
	while (cap < n)
		cap *= 2;
	if (cap > TTOA_FRAMES_MAX)
		cap = TTOA_FRAMES_MAX;
	nc = (size_t)cap;
	if (!(p = realloc(d->frames, nc * sizeof(*d->frames))))
		return -1;
	d->frames = p;
	memset(d->frames + oc, 0, (nc - oc) * sizeof(*d->frames));
	if (!(p = realloc(d->cel, nc * nl * sizeof(*d->cel))))
		return -1;
	d->cel = p;
	memset(d->cel + oc * nl, 0, (nc - oc) * nl * sizeof(*d->cel));
	if (!(p = realloc(d->merged, nc * ncl * sizeof(*d->merged))))
		return -1;
	d->merged = p;
	memset(d->merged + oc * ncl, 0, (nc - oc) * ncl * sizeof(*d->merged));
	if (!(p = realloc(d->orient, nc * ncl)))
		return -1;
	d->orient = p;
	memset(d->orient + oc * ncl, 0, (nc - oc) * ncl);
	if (!(p = realloc(d->pend, nc * ncl)))
		return -1;
	d->pend = p;
	memset(d->pend + oc * ncl, 0, (nc - oc) * ncl);
	if (!(p = realloc(d->dirty, nc * sizeof(*d->dirty))))
		return -1;
	d->dirty = p;
	memset(d->dirty + oc, 0, (nc - oc) * sizeof(*d->dirty));
	d->cap_frames = cap;
	return 0;
}

int doc_reserve_anims(struct doc *d) {
	struct doc_anim *a;

	if (d->cap_anims == TTOA_ANIMS_MAX)
		return 0;
	if (!(a = realloc(d->anims, TTOA_ANIMS_MAX * sizeof(*a))))
		return -1;
	memset(a + d->cap_anims, 0,
	       (size_t)(TTOA_ANIMS_MAX - d->cap_anims) * sizeof(*a));
	d->anims = a;
	d->cap_anims = TTOA_ANIMS_MAX;
	return 0;
}

int doc_reserve_ramps(struct doc *d) {
	struct doc_ramp *r;

	if (d->cap_ramps == TTOAP_RAMPS_MAX)
		return 0;
	if (!(r = realloc(d->ramps, TTOAP_RAMPS_MAX * sizeof(*r))))
		return -1;
	memset(r + d->cap_ramps, 0,
	       (size_t)(TTOAP_RAMPS_MAX - d->cap_ramps) * sizeof(*r));
	d->ramps = r;
	d->cap_ramps = TTOAP_RAMPS_MAX;
	return 0;
}

struct astash *astash_new(int n, int nlayers, int ncells) {
	struct astash *s = calloc(1, sizeof(*s));

	if (!s)
		return NULL;
	s->n = n;
	s->nlayers = nlayers;
	s->ncells = ncells;
	s->frames = calloc((size_t)n, sizeof(*s->frames));
	s->cels = calloc((size_t)n * (size_t)nlayers, sizeof(*s->cels));
	if (!s->frames || !s->cels) {
		free(s->frames);
		free(s->cels);
		free(s);
		return NULL;
	}
	return s;
}

void astash_free(struct astash *s) {
	if (!s)
		return;
	if (s->owned) {
		for (size_t i = 0; i < (size_t)s->n * (size_t)s->nlayers; i++) {
			if (!s->cels[i])
				continue;
			for (int c = 0; c < s->ncells; c++)
				tile_unref(s->cels[i][c]);
			free(s->cels[i]);
		}
		for (int f = 0; f < s->n; f++)
			free(s->frames[f].pal);
	}
	free(s->frames);
	free(s->cels);
	free(s);
}

static void anim_frames_in(struct doc *d, int at, struct astash *s) {
	int n = s->n;
	size_t nl = (size_t)d->nlayers, ncl = (size_t)d->ncells;
	size_t b = (size_t)at * ncl, sh = (size_t)n * ncl;
	size_t total = (size_t)d->nframes * ncl, tail = (size_t)(d->nframes - at);

	for (size_t i = 0; i < d->npend; i++)
		if (d->pendq[i] >= b)
			d->pendq[i] += (uint32_t)sh;
	memmove(d->merged + b + sh, d->merged + b,
	        (total - b) * sizeof(*d->merged));
	memset(d->merged + b, 0, sh * sizeof(*d->merged));
	memmove(d->orient + b + sh, d->orient + b, total - b);
	memset(d->orient + b, 0, sh);
	memmove(d->pend + b + sh, d->pend + b, total - b);
	memset(d->pend + b, 0, sh);
	memmove(d->dirty + at + n, d->dirty + at, tail * sizeof(*d->dirty));
	memset(d->dirty + at, 0, (size_t)n * sizeof(*d->dirty));
	memmove(d->cel + ((size_t)at + (size_t)n) * nl, d->cel + (size_t)at * nl,
	        tail * nl * sizeof(*d->cel));
	memcpy(d->cel + (size_t)at * nl, s->cels, (size_t)n * nl * sizeof(*d->cel));
	memmove(d->frames + at + n, d->frames + at, tail * sizeof(*d->frames));
	memcpy(d->frames + at, s->frames, (size_t)n * sizeof(*d->frames));
	d->nframes += n;
	s->owned = 0;
	for (int f = at; f < at + n; f++)
		for (int c = 0; c < d->ncells; c++)
			for (size_t l = 0; l < nl; l++) {
				struct tile **cl = d->cel[(size_t)f * nl + l];

				if (cl && cl[c]) {
					doc_pend(d, f, c);
					break;
				}
			}
}

static void anim_frames_out(struct doc *d, int at, struct astash *s) {
	int n = s->n;
	size_t nl = (size_t)d->nlayers, ncl = (size_t)d->ncells;
	size_t b = (size_t)at * ncl, sh = (size_t)n * ncl, k = 0;
	size_t total = (size_t)d->nframes * ncl;
	size_t tail = (size_t)(d->nframes - at - n);

	for (size_t i = 0; i < d->npend; i++) {
		uint32_t q = d->pendq[i];

		if (q >= b && q < b + sh) {
			d->pend[q] = 0;
			continue;
		}
		d->pendq[k++] = q >= b + sh ? q - (uint32_t)sh : q;
	}
	d->npend = k;
	for (size_t i = b; i < b + sh; i++)
		tclasses_put(&d->classes, d->merged[i]);
	memmove(d->merged + b, d->merged + b + sh,
	        (total - b - sh) * sizeof(*d->merged));
	memset(d->merged + total - sh, 0, sh * sizeof(*d->merged));
	memmove(d->orient + b, d->orient + b + sh, total - b - sh);
	memset(d->orient + total - sh, 0, sh);
	memmove(d->pend + b, d->pend + b + sh, total - b - sh);
	memset(d->pend + total - sh, 0, sh);
	memmove(d->dirty + at, d->dirty + at + n, tail * sizeof(*d->dirty));
	memset(d->dirty + d->nframes - n, 0, (size_t)n * sizeof(*d->dirty));
	memcpy(s->cels, d->cel + (size_t)at * nl, (size_t)n * nl * sizeof(*d->cel));
	memmove(d->cel + (size_t)at * nl, d->cel + ((size_t)at + (size_t)n) * nl,
	        tail * nl * sizeof(*d->cel));
	memset(d->cel + ((size_t)d->nframes - (size_t)n) * nl, 0,
	       (size_t)n * nl * sizeof(*d->cel));
	memcpy(s->frames, d->frames + at, (size_t)n * sizeof(*d->frames));
	memmove(d->frames + at, d->frames + at + n, tail * sizeof(*d->frames));
	memset(d->frames + d->nframes - n, 0, (size_t)n * sizeof(*d->frames));
	d->nframes -= n;
	s->owned = 1;
}

static void anim_refirst(struct doc *d) {
	int f = 1;

	for (int a = 0; a < d->nanims; a++) {
		d->anims[a].first = f;
		f += d->anims[a].n;
	}
}

void doc_insert_anim(struct doc *d, int ai, struct astash *s) {
	anim_frames_in(d, ai < d->nanims ? d->anims[ai].first : d->nframes, s);
	memmove(d->anims + ai + 1, d->anims + ai,
	        (size_t)(d->nanims - ai) * sizeof(*d->anims));
	d->anims[ai] = s->anim;
	d->anims[ai].n = s->n;
	d->nanims++;
	anim_refirst(d);
}

void doc_remove_anim(struct doc *d, int ai, struct astash *s) {
	anim_frames_out(d, d->anims[ai].first, s);
	s->anim = d->anims[ai];
	memmove(d->anims + ai, d->anims + ai + 1,
	        (size_t)(d->nanims - ai - 1) * sizeof(*d->anims));
	d->nanims--;
	memset(d->anims + d->nanims, 0, sizeof(*d->anims));
	anim_refirst(d);
}

void doc_insert_frames(struct doc *d, int ai, int k, struct astash *s) {
	anim_frames_in(d, d->anims[ai].first + k, s);
	d->anims[ai].n += s->n;
	anim_refirst(d);
}

void doc_remove_frames(struct doc *d, int ai, int k, struct astash *s) {
	anim_frames_out(d, d->anims[ai].first + k, s);
	d->anims[ai].n -= s->n;
	anim_refirst(d);
}

static void anim_reverse(void *base, size_t esz, size_t i, size_t j) {
	uint8_t *p = base;

	while (i + 1 < j) {
		uint8_t *a = p + i * esz, *b = p + --j * esz;

		for (size_t k = 0; k < esz; k++) {
			uint8_t t = a[k];

			a[k] = b[k];
			b[k] = t;
		}
		i++;
	}
}

static void anim_rotate(void *base, size_t esz, size_t lo, size_t mid,
                        size_t hi) {
	anim_reverse(base, esz, lo, mid);
	anim_reverse(base, esz, mid, hi);
	anim_reverse(base, esz, lo, hi);
}

static void anim_rotate_frames(struct doc *d, int lo, int mid, int hi) {
	size_t nl = (size_t)d->nlayers, ncl = (size_t)d->ncells;
	size_t l = (size_t)lo, m = (size_t)mid, h = (size_t)hi;

	anim_rotate(d->frames, sizeof(*d->frames), l, m, h);
	anim_rotate(d->cel, nl * sizeof(*d->cel), l, m, h);
	anim_rotate(d->merged, ncl * sizeof(*d->merged), l, m, h);
	anim_rotate(d->orient, ncl, l, m, h);
	anim_rotate(d->pend, ncl, l, m, h);
	anim_rotate(d->dirty, sizeof(*d->dirty), l, m, h);
	for (size_t i = 0; i < d->npend; i++) {
		size_t q = d->pendq[i], f = q / ncl;

		if (f < l || f >= h)
			continue;
		f = f >= m ? l + (f - m) : f + (h - m);
		d->pendq[i] = (uint32_t)(f * ncl + q % ncl);
	}
}

void doc_move_frame(struct doc *d, int from, int to) {
	if (from < to)
		anim_rotate_frames(d, from, from + 1, to + 1);
	else if (from > to)
		anim_rotate_frames(d, to, from, from + 1);
}

void doc_move_anim(struct doc *d, int from, int to) {
	struct doc_anim a = d->anims[from];

	if (from < to) {
		anim_rotate_frames(d, a.first, a.first + a.n,
		                   d->anims[to].first + d->anims[to].n);
		memmove(d->anims + from, d->anims + from + 1,
		        (size_t)(to - from) * sizeof(*d->anims));
	} else if (from > to) {
		anim_rotate_frames(d, d->anims[to].first, a.first, a.first + a.n);
		memmove(d->anims + to + 1, d->anims + to,
		        (size_t)(from - to) * sizeof(*d->anims));
	}
	d->anims[to] = a;
	anim_refirst(d);
}

static int anim_pal_find(const struct doc_frame *fr, int entry, int *at) {
	int i = 0;

	while (i < fr->npal && fr->pal[i].entry < entry)
		i++;
	*at = i;
	return i < fr->npal && fr->pal[i].entry == entry;
}

void doc_frame_pal_put(struct doc *d, int f, int entry,
                       const struct doc_color *c) {
	struct doc_frame *fr = &d->frames[f];
	int i, found = anim_pal_find(fr, entry, &i);

	if (c && found) {
		fr->pal[i].color = *c;
	} else if (c) {
		memmove(fr->pal + i + 1, fr->pal + i,
		        (size_t)(fr->npal - i) * sizeof(*fr->pal));
		fr->pal[i] = (struct doc_palchg){entry, *c};
		fr->npal++;
	} else if (found) {
		memmove(fr->pal + i, fr->pal + i + 1,
		        (size_t)(fr->npal - i - 1) * sizeof(*fr->pal));
		fr->npal--;
	}
	d->pal_dirty[entry / 8] |= (uint8_t)(1u << entry % 8);
}

void doc_ramp_put(struct doc *d, int i, const struct doc_ramp *from,
                  const struct doc_ramp *to) {
	if (!from) {
		memmove(d->ramps + i + 1, d->ramps + i,
		        (size_t)(d->nramps - i) * sizeof(*d->ramps));
		d->ramps[i] = *to;
		d->nramps++;
	} else if (!to) {
		memmove(d->ramps + i, d->ramps + i + 1,
		        (size_t)(d->nramps - i - 1) * sizeof(*d->ramps));
		d->nramps--;
		memset(d->ramps + d->nramps, 0, sizeof(*d->ramps));
	} else {
		d->ramps[i] = *to;
	}
}

static int anim_ramp_ok(const struct doc *d, const struct doc_ramp *r) {
	if (!doc_label_ok(r->name) || r->n < 1 || r->n > TTOAP_PALETTE_MAX)
		return 0;
	for (int i = 0; i < r->n; i++) {
		if (r->entries[i] < 1 || r->entries[i] >= d->npal)
			return 0;
		for (int j = 0; j < i; j++)
			if (r->entries[i] == r->entries[j])
				return 0;
	}
	return 1;
}

static struct doc_ramp *anim_ramp_copy(const struct doc_ramp *r) {
	struct doc_ramp *c = calloc(1, sizeof(*c));

	if (!c)
		return NULL;
	strcpy(c->name, r->name);
	c->n = r->n;
	memcpy(c->entries, r->entries, (size_t)r->n);
	return c;
}

static int anim_ramp_same(const struct doc_ramp *a, const struct doc_ramp *b) {
	return !strcmp(a->name, b->name) && a->n == b->n &&
	       !memcmp(a->entries, b->entries, (size_t)a->n);
}

static int anim_ramp_step(struct doc *d, int i, struct doc_ramp *old,
                          struct doc_ramp *new) {
	doc_ramp_put(d, i, old, new);
	if (doc_step(d, OP_RAMP, i, 0, old, new) < 0) {
		doc_ramp_put(d, i, new, old);
		free(old);
		free(new);
		return -1;
	}
	return 0;
}

int doc_ramp_set(struct doc *d, int i, const struct doc_ramp *r) {
	struct doc_ramp *old = NULL, *new;

	if (d->act || i < 0 || i > d->nramps ||
	    (i == d->nramps && d->nramps == TTOAP_RAMPS_MAX) || !anim_ramp_ok(d, r))
		return -2;
	if (i < d->nramps && anim_ramp_same(&d->ramps[i], r))
		return 0;
	if (doc_reserve_ramps(d) < 0 || !(new = anim_ramp_copy(r)))
		return -1;
	if (i < d->nramps && !(old = anim_ramp_copy(&d->ramps[i]))) {
		free(new);
		return -1;
	}
	return anim_ramp_step(d, i, old, new);
}

int doc_ramp_del(struct doc *d, int i) {
	struct doc_ramp *old;

	if (d->act || i < 0 || i >= d->nramps)
		return -2;
	if (!(old = anim_ramp_copy(&d->ramps[i])))
		return -1;
	return anim_ramp_step(d, i, old, NULL);
}

int doc_ramp_find(const struct doc *d, int i, int v) {
	if (i < 0 || i >= d->nramps)
		return -1;
	for (int k = 0; k < d->ramps[i].n; k++)
		if (d->ramps[i].entries[k] == v)
			return k;
	return -1;
}

int doc_color_same(const struct doc_color *a, const struct doc_color *b) {
	return !memcmp(&a->c, &b->c, sizeof(a->c)) &&
	       (a->c.kind != TTOA_NAMED || !strcmp(a->name, b->name));
}

static int anim_cycle_frame(struct doc *d, const struct doc_ramp *r, int dir,
                            int step, struct doc_frame *f) {
	int n = r->n;

	if (!(f->pal = calloc((size_t)n, sizeof(*f->pal))))
		return -1;
	f->cap_pal = n;
	for (int j = 0; j < n; j++) {
		int src = ((j - dir * step) % n + n) % n, at;
		const struct doc_color *c = &d->pal[r->entries[src]];

		if (doc_color_same(c, &d->pal[r->entries[j]]))
			continue;
		anim_pal_find(f, r->entries[j], &at);
		memmove(f->pal + at + 1, f->pal + at,
		        (size_t)(f->npal - at) * sizeof(*f->pal));
		f->pal[at] = (struct doc_palchg){r->entries[j], *c};
		f->npal++;
	}
	return 0;
}

static int anim_copy_base(const struct doc *d, struct astash *s, int k) {
	for (int l = 0; l < d->nlayers; l++) {
		struct tile **c = doc_cel(d, 0, l), **o;

		if (!c)
			continue;
		if (!(o = malloc((size_t)d->ncells * sizeof(*o))))
			return -1;
		for (int i = 0; i < d->ncells; i++)
			o[i] = tile_ref(c[i]);
		s->cels[(size_t)k * (size_t)d->nlayers + (size_t)l] = o;
	}
	return 0;
}

int doc_anim_cycle(struct doc *d, int ramp, int dir, int ms, const char *name) {
	const struct doc_ramp *r;
	struct astash *s;
	int ai = d->nanims, rc;

	if (d->act || ramp < 0 || ramp >= d->nramps || (dir != 1 && dir != -1) ||
	    ms < 1 || ms > UINT16_MAX || !doc_name_ok(name) ||
	    d->nanims == TTOA_ANIMS_MAX)
		return -2;
	r = &d->ramps[ramp];
	if (r->n < 2 || d->nframes + r->n > TTOA_FRAMES_MAX)
		return -2;
	for (int i = 0; i < r->n; i++)
		for (int j = 0; j < i; j++)
			if (r->entries[i] == r->entries[j])
				return -2;
	for (int a = 0; a < d->nanims; a++)
		if (!strcmp(d->anims[a].name, name))
			return -2;
	if ((rc = doc_reserve_frames(d, d->nframes + r->n)) < 0 ||
	    (rc = doc_reserve_anims(d)) < 0)
		return rc;
	if (!(s = astash_new(r->n, d->nlayers, d->ncells)))
		return -1;
	s->owned = 1;
	strcpy(s->anim.name, name);
	s->anim.loop = 1;
	for (int k = 0; k < r->n; k++) {
		s->frames[k].duration = ms;
		if (anim_cycle_frame(d, r, dir, k, &s->frames[k]) < 0 ||
		    anim_copy_base(d, s, k) < 0) {
			astash_free(s);
			return -1;
		}
	}
	doc_insert_anim(d, ai, s);
	if (doc_step(d, OP_ANIM_IN, ai, 0, s, NULL) < 0) {
		doc_remove_anim(d, ai, s);
		astash_free(s);
		return -1;
	}
	if (doc_flush(d) < 0)
		return -1;
	return ai;
}

static int anim_name_free(const struct doc *d, const char *name, int skip) {
	for (int a = 0; a < d->nanims; a++)
		if (a != skip && !strcmp(d->anims[a].name, name))
			return 0;
	return 1;
}

static int anim_copy(const struct doc *d, struct astash *s, int src) {
	for (int k = 0; k < s->n; k++) {
		const struct doc_frame *from = &d->frames[src + k];
		struct doc_frame *to = &s->frames[k];

		to->duration = src + k ? from->duration : DOC_FRAME_MS;
		if (from->npal) {
			if (!(to->pal = malloc((size_t)from->npal * sizeof(*to->pal))))
				return -1;
			memcpy(to->pal, from->pal, (size_t)from->npal * sizeof(*to->pal));
			to->npal = to->cap_pal = from->npal;
		}
		for (int l = 0; l < d->nlayers; l++) {
			struct tile **c = doc_cel(d, src + k, l), **o;

			if (!c)
				continue;
			if (!(o = malloc((size_t)d->ncells * sizeof(*o))))
				return -1;
			for (int i = 0; i < d->ncells; i++)
				o[i] = tile_ref(c[i]);
			s->cels[(size_t)k * (size_t)d->nlayers + (size_t)l] = o;
		}
	}
	return 0;
}

static struct astash *anim_take(struct doc *d, int n, int src) {
	struct astash *s;

	if (doc_reserve_frames(d, d->nframes + n) < 0 || doc_reserve_anims(d) < 0 ||
	    !(s = astash_new(n, d->nlayers, d->ncells)))
		return NULL;
	s->owned = 1;
	if (src >= 0 && anim_copy(d, s, src) < 0) {
		astash_free(s);
		return NULL;
	}
	return s;
}

static int anim_in(struct doc *d, int ai, struct astash *s) {
	doc_insert_anim(d, ai, s);
	if (doc_step(d, OP_ANIM_IN, ai, 0, s, NULL) < 0) {
		doc_remove_anim(d, ai, s);
		astash_free(s);
		return -1;
	}
	return doc_flush(d) < 0 ? -1 : ai;
}

int doc_anim_add(struct doc *d, int ai, const char *name) {
	struct astash *s;

	if (d->act || ai < 0 || ai > d->nanims || d->nanims == TTOA_ANIMS_MAX ||
	    d->nframes == TTOA_FRAMES_MAX || !doc_name_ok(name) ||
	    !anim_name_free(d, name, -1))
		return -2;
	if (!(s = anim_take(d, 1, 0)))
		return -1;
	strcpy(s->anim.name, name);
	s->anim.loop = 1;
	return anim_in(d, ai, s);
}

int doc_anim_dup(struct doc *d, int ai, const char *name) {
	struct astash *s;

	if (d->act || ai < 0 || ai >= d->nanims || d->nanims == TTOA_ANIMS_MAX ||
	    d->nframes + d->anims[ai].n > TTOA_FRAMES_MAX || !doc_name_ok(name) ||
	    !anim_name_free(d, name, -1))
		return -2;
	if (!(s = anim_take(d, d->anims[ai].n, d->anims[ai].first)))
		return -1;
	s->anim = d->anims[ai];
	strcpy(s->anim.name, name);
	return anim_in(d, ai + 1, s);
}

int doc_anim_del(struct doc *d, int ai) {
	struct astash *s;

	if (d->act || ai < 0 || ai >= d->nanims)
		return -2;
	if (!(s = astash_new(d->anims[ai].n, d->nlayers, d->ncells)))
		return -1;
	doc_remove_anim(d, ai, s);
	if (doc_step(d, OP_ANIM_OUT, ai, 0, s, NULL) < 0) {
		doc_insert_anim(d, ai, s);
		astash_free(s);
		return -1;
	}
	return doc_flush(d);
}

int doc_anim_move(struct doc *d, int from, int to) {
	if (d->act || from < 0 || from >= d->nanims || to < 0 || to >= d->nanims)
		return -2;
	if (from == to)
		return 0;
	doc_move_anim(d, from, to);
	if (doc_step(d, OP_ANIM_MOVE, from, to, NULL, NULL) < 0) {
		doc_move_anim(d, to, from);
		return -1;
	}
	return 0;
}

int doc_anim_set(struct doc *d, int ai, const char *name, int loop) {
	struct doc_anim *old, *new;

	if (d->act || ai < 0 || ai >= d->nanims || !doc_name_ok(name) ||
	    !anim_name_free(d, name, ai))
		return -2;
	loop = loop != 0;
	if (!strcmp(d->anims[ai].name, name) && d->anims[ai].loop == loop)
		return 0;
	old = calloc(1, sizeof(*old));
	new = calloc(1, sizeof(*new));
	if (!old || !new) {
		free(old);
		free(new);
		return -1;
	}
	strcpy(old->name, d->anims[ai].name);
	old->loop = d->anims[ai].loop;
	strcpy(new->name, name);
	new->loop = loop;
	doc_anim_meta(d, ai, new);
	if (doc_step(d, OP_ANIM_META, ai, 0, old, new) < 0) {
		doc_anim_meta(d, ai, old);
		free(old);
		free(new);
		return -1;
	}
	return 0;
}

void doc_anim_meta(struct doc *d, int ai, const struct doc_anim *a) {
	strcpy(d->anims[ai].name, a->name);
	d->anims[ai].loop = a->loop;
}

int doc_frames_copy(struct doc *d, int src, int n, int ai, int k) {
	struct astash *s;

	if (d->act || n < 1 || src < 0 || src > d->nframes - n || ai < 0 ||
	    ai >= d->nanims || k < 0 || k > d->anims[ai].n ||
	    d->nframes + n > TTOA_FRAMES_MAX)
		return -2;
	if (!(s = anim_take(d, n, src)))
		return -1;
	doc_insert_frames(d, ai, k, s);
	if (doc_step(d, OP_FRAMES_IN, ai, k, s, NULL) < 0) {
		doc_remove_frames(d, ai, k, s);
		astash_free(s);
		return -1;
	}
	return doc_flush(d);
}

int doc_frames_del(struct doc *d, int ai, int k, int n) {
	struct astash *s;

	if (d->act || ai < 0 || ai >= d->nanims || n < 1 || k < 0 ||
	    k + n > d->anims[ai].n || n == d->anims[ai].n)
		return -2;
	if (!(s = astash_new(n, d->nlayers, d->ncells)))
		return -1;
	doc_remove_frames(d, ai, k, s);
	if (doc_step(d, OP_FRAMES_OUT, ai, k, s, NULL) < 0) {
		doc_insert_frames(d, ai, k, s);
		astash_free(s);
		return -1;
	}
	return doc_flush(d);
}

int doc_frame_move(struct doc *d, int ai, int from, int to) {
	int f, t;

	if (d->act || ai < 0 || ai >= d->nanims || from < 0 ||
	    from >= d->anims[ai].n || to < 0 || to >= d->anims[ai].n)
		return -2;
	if (from == to)
		return 0;
	f = d->anims[ai].first + from;
	t = d->anims[ai].first + to;
	doc_move_frame(d, f, t);
	if (doc_step(d, OP_FRAME_MOVE, f, t, NULL, NULL) < 0) {
		doc_move_frame(d, t, f);
		return -1;
	}
	return 0;
}

int doc_frames_ms(struct doc *d, int f, int n, int ms) {
	if (d->act || f < 1 || n < 1 || f > d->nframes - n || ms < 1 ||
	    ms > UINT16_MAX)
		return -2;
	if (doc_begin(d) < 0)
		return -1;
	for (int i = f; i < f + n; i++) {
		int *v;

		if (d->frames[i].duration == ms)
			continue;
		if (!(v = malloc(2 * sizeof(*v))) ||
		    act_op(d, OP_FRAME_MS, i, 0, v, NULL) < 0) {
			free(v);
			doc_cancel(d);
			return -1;
		}
		v[0] = d->frames[i].duration;
		v[1] = ms;
		d->frames[i].duration = ms;
	}
	return doc_end(d);
}

static int anim_pal_reserve(struct doc_frame *fr) {
	struct doc_palchg *p;

	if (fr->cap_pal == TTOAP_PALETTE_MAX)
		return 0;
	if (!(p = realloc(fr->pal, TTOAP_PALETTE_MAX * sizeof(*p))))
		return -1;
	fr->pal = p;
	fr->cap_pal = TTOAP_PALETTE_MAX;
	return 0;
}

static int anim_frame_pal_op(struct doc *d, int f, int entry,
                             const struct doc_color *from,
                             const struct doc_color *to) {
	struct doc_color *old = NULL, *new = NULL;

	if ((from && !(old = malloc(sizeof(*old)))) ||
	    (to && !(new = malloc(sizeof(*new))))) {
		free(old);
		free(new);
		return -1;
	}
	if (old)
		*old = *from;
	if (new)
		*new = *to;
	if (act_op(d, OP_FRAME_PAL, f, entry, old, new) < 0) {
		free(old);
		free(new);
		return -1;
	}
	doc_frame_pal_put(d, f, entry, to);
	return 0;
}

int doc_frame_color(struct doc *d, int f, int entry,
                    const struct doc_color *c) {
	struct doc_frame *fr;
	struct doc_color n;
	int at, found;

	if (d->act || f < 1 || f >= d->nframes || entry < 1 || entry >= d->npal ||
	    (c && !doc_color_ok(c)))
		return -2;
	fr = &d->frames[f];
	found = anim_pal_find(fr, entry, &at);
	if (c) {
		n = *c;
		doc_color_norm(&n);
	}
	if (found ? c && doc_color_same(&fr->pal[at].color, &n) : !c)
		return 0;
	if (!found && anim_pal_reserve(fr) < 0)
		return -1;
	if (doc_begin(d) < 0)
		return -1;
	if (anim_frame_pal_op(d, f, entry, found ? &fr->pal[at].color : NULL,
	                      c ? &n : NULL) < 0) {
		doc_cancel(d);
		return -1;
	}
	return doc_end(d);
}

int doc_frame_ripple(struct doc *d, const struct doc_color *from,
                     const struct doc_color *to) {
	for (int f = 1; f < d->nframes; f++)
		for (int i = 0; i < d->frames[f].npal; i++) {
			const struct doc_palchg *p = &d->frames[f].pal[i];

			if (doc_color_same(&p->color, from) &&
			    anim_frame_pal_op(d, f, p->entry, &p->color, to) < 0)
				return -1;
		}
	return 0;
}

int doc_anim_at(const struct doc *d, int ai, uint64_t ms) {
	const struct doc_anim *a;
	uint64_t total = 0;

	if (ai < 0 || ai >= d->nanims)
		return 0;
	a = &d->anims[ai];
	for (int k = 0; k < a->n; k++)
		total += (uint64_t)d->frames[a->first + k].duration;
	if (!total)
		return a->first;
	if (a->loop)
		ms %= total;
	for (int k = 0; k < a->n; k++) {
		uint64_t len = (uint64_t)d->frames[a->first + k].duration;

		if (ms < len)
			return a->first + k;
		ms -= len;
	}
	return a->first + a->n - 1;
}

void doc_frame_palette(const struct doc *d, int f, struct doc_color *out) {
	memcpy(out, d->pal, (size_t)d->npal * sizeof(*out));
	for (int i = 0; f > 0 && i < d->frames[f].npal; i++)
		out[d->frames[f].pal[i].entry] = d->frames[f].pal[i].color;
}
