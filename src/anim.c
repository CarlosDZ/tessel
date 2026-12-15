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

void doc_insert_anim(struct doc *d, int ai, struct astash *s) {
	int at = ai < d->nanims ? d->anims[ai].first : d->nframes, n = s->n;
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
	for (int a = ai; a < d->nanims; a++)
		d->anims[a].first += n;
	memmove(d->anims + ai + 1, d->anims + ai,
	        (size_t)(d->nanims - ai) * sizeof(*d->anims));
	d->anims[ai] = s->anim;
	d->anims[ai].first = at;
	d->anims[ai].n = n;
	d->nanims++;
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

void doc_remove_anim(struct doc *d, int ai, struct astash *s) {
	int at = d->anims[ai].first, n = d->anims[ai].n;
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
	s->anim = d->anims[ai];
	memmove(d->anims + ai, d->anims + ai + 1,
	        (size_t)(d->nanims - ai - 1) * sizeof(*d->anims));
	d->nanims--;
	memset(d->anims + d->nanims, 0, sizeof(*d->anims));
	for (int a = ai; a < d->nanims; a++)
		d->anims[a].first -= n;
	d->nframes -= n;
	s->owned = 1;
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

static int anim_color_same(const struct doc_color *a,
                           const struct doc_color *b) {
	return !memcmp(&a->c, &b->c, sizeof(a->c)) &&
	       (a->c.kind != TTOA_NAMED || !strcmp(a->name, b->name));
}

static int anim_cycle_frame(struct doc *d, const struct doc_ramp *r, int dir,
                            int step, struct doc_frame *f) {
	int n = r->n;

	if (!(f->pal = calloc((size_t)n, sizeof(*f->pal))))
		return -1;
	for (int j = 0; j < n; j++) {
		int src = ((j - dir * step) % n + n) % n;
		const struct doc_color *c = &d->pal[r->entries[src]];

		if (anim_color_same(c, &d->pal[r->entries[j]]))
			continue;
		f->pal[f->npal++] = (struct doc_palchg){r->entries[j], *c};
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
