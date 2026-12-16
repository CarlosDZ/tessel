#include "undo.h"

#include <stdlib.h>
#include <string.h>

void stash_free(struct stash *s) {
	if (!s)
		return;
	if (s->owned)
		for (int f = 0; f < s->nframes; f++) {
			if (!s->cels[f])
				continue;
			for (int i = 0; i < s->ncells; i++)
				tile_unref(s->cels[f][i]);
			free(s->cels[f]);
		}
	free(s);
}

static void undo_op_free(struct op *o) {
	switch (o->kind) {
	case OP_TILE:
		tile_unref(o->p);
		tile_unref(o->q);
		break;
	case OP_LAYER_IN:
	case OP_LAYER_OUT:
		stash_free(o->p);
		break;
	case OP_ANIM_IN:
	case OP_ANIM_OUT:
	case OP_FRAMES_IN:
	case OP_FRAMES_OUT:
		astash_free(o->p);
		break;
	case OP_SEL:
		sel_clear(o->p);
		sel_clear(o->q);
		free(o->p);
		free(o->q);
		break;
	default:
		free(o->p);
		free(o->q);
	}
}

void act_free(struct act *a) {
	if (!a)
		return;
	for (size_t i = 0; i < a->n; i++)
		undo_op_free(&a->ops[i]);
	free(a->ops);
	free(a->seen);
	free(a);
}

static uint32_t undo_hash(uint32_t cel, uint32_t cell) {
	return cel * 2654435761u ^ cell * 40503u;
}

static int undo_seen_grow(struct act *a) {
	uint32_t cap = a->seen_cap ? a->seen_cap * 2 : 64;
	uint32_t *seen = calloc(cap, sizeof(*seen));

	if (!seen)
		return -1;
	for (uint32_t i = 0; i < a->seen_cap; i++) {
		uint32_t k = a->seen[i], j;
		const struct op *o;

		if (!k)
			continue;
		o = &a->ops[k - 1];
		for (j = undo_hash((uint32_t)o->a, (uint32_t)o->b) & (cap - 1); seen[j];
		     j = (j + 1) & (cap - 1))
			;
		seen[j] = k;
	}
	free(a->seen);
	a->seen = seen;
	a->seen_cap = cap;
	return 0;
}

static int undo_ops_grow(struct act *a) {
	size_t cap;
	struct op *ops;

	if (a->n < a->cap)
		return 0;
	cap = a->cap ? a->cap * 2 : 16;
	if (!(ops = realloc(a->ops, cap * sizeof(*ops))))
		return -1;
	a->ops = ops;
	a->cap = cap;
	return 0;
}

int act_tile(struct doc *d, uint32_t cel, uint32_t cell) {
	struct act *a = d->act;
	uint32_t j;

	if ((a->seen_n + 1) * 2 > a->seen_cap && undo_seen_grow(a) < 0)
		return -1;
	for (j = undo_hash(cel, cell) & (a->seen_cap - 1); a->seen[j];
	     j = (j + 1) & (a->seen_cap - 1)) {
		const struct op *o = &a->ops[a->seen[j] - 1];

		if ((uint32_t)o->a == cel && (uint32_t)o->b == cell)
			return 0;
	}
	if (undo_ops_grow(a) < 0)
		return -1;
	a->ops[a->n] = (struct op){OP_TILE, (int)cel, (int)cell,
	                           tile_ref(d->cel[cel][cell]), NULL};
	a->seen[j] = (uint32_t)++a->n;
	a->seen_n++;
	return 0;
}

void act_seal(struct doc *d) {
	struct act *a = d->act;

	for (size_t i = a->sealed; i < a->n; i++) {
		struct op *o = &a->ops[i];
		struct tile **c;

		if (o->kind != OP_TILE)
			continue;
		c = d->cel[o->a];
		if (c[o->b] && tile_blank(c[o->b]->px)) {
			tile_unref(c[o->b]);
			c[o->b] = NULL;
		}
		o->q = tile_ref(c[o->b]);
	}
	a->sealed = a->n;
	if (a->seen)
		memset(a->seen, 0, a->seen_cap * sizeof(*a->seen));
	a->seen_n = 0;
}

int act_op(struct doc *d, int kind, int a, int b, void *p, void *q) {
	struct act *ac = d->act;

	act_seal(d);
	if (undo_ops_grow(ac) < 0)
		return -1;
	ac->ops[ac->n++] = (struct op){kind, a, b, p, q};
	ac->sealed = ac->n;
	return 0;
}

static void undo_pal(struct doc *d, int e) {
	d->pal_dirty[e / 8] |= (uint8_t)(1u << e % 8);
}

static void undo_op(struct doc *d, struct op *o, int forward) {
	switch (o->kind) {
	case OP_TILE:
		doc_set_tile(d, (uint32_t)o->a, (uint32_t)o->b, forward ? o->q : o->p);
		break;
	case OP_LAYER_IN:
	case OP_LAYER_OUT:
		if (forward == (o->kind == OP_LAYER_IN))
			doc_insert_layer(d, o->a, o->p);
		else
			doc_remove_layer(d, o->a, o->p);
		break;
	case OP_LAYER_MOVE:
		doc_move_layer(d, forward ? o->a : o->b, forward ? o->b : o->a);
		break;
	case OP_LAYER_NAME:
		strcpy(d->layers[o->a].name, forward ? o->q : o->p);
		break;
	case OP_REF_IN:
	case OP_REF_OUT:
		if (forward == (o->kind == OP_REF_IN)) {
			doc_ref_put(d, o->a, o->p);
			o->p = NULL;
		} else
			o->p = doc_ref_take(d, o->a);
		break;
	case OP_PAL:
		d->pal[o->a] = *(struct doc_color *)(forward ? o->q : o->p);
		undo_pal(d, o->a);
		break;
	case OP_NPAL:
		if (forward) {
			d->pal[o->a] = *(struct doc_color *)o->p;
			d->npal = o->a + 1;
		} else {
			memset(&d->pal[o->a], 0, sizeof(d->pal[o->a]));
			d->npal = o->a;
		}
		undo_pal(d, o->a);
		break;
	case OP_SEL:
		sel_clear(&d->sel);
		sel_copy(&d->sel, forward ? o->q : o->p);
		break;
	case OP_RAMP:
		doc_ramp_put(d, o->a, forward ? o->p : o->q, forward ? o->q : o->p);
		break;
	case OP_ANIM_IN:
	case OP_ANIM_OUT:
		if (forward == (o->kind == OP_ANIM_IN))
			doc_insert_anim(d, o->a, o->p);
		else
			doc_remove_anim(d, o->a, o->p);
		break;
	case OP_FRAMES_IN:
	case OP_FRAMES_OUT:
		if (forward == (o->kind == OP_FRAMES_IN))
			doc_insert_frames(d, o->a, o->b, o->p);
		else
			doc_remove_frames(d, o->a, o->b, o->p);
		break;
	case OP_ANIM_MOVE:
		doc_move_anim(d, forward ? o->a : o->b, forward ? o->b : o->a);
		break;
	case OP_FRAME_MOVE:
		doc_move_frame(d, forward ? o->a : o->b, forward ? o->b : o->a);
		break;
	case OP_ANIM_META:
		doc_anim_meta(d, o->a, forward ? o->q : o->p);
		break;
	case OP_FRAME_MS:
		d->frames[o->a].duration = ((int *)o->p)[forward ? 1 : 0];
		break;
	case OP_FRAME_PAL:
		doc_frame_pal_put(d, o->a, o->b, forward ? o->q : o->p);
		break;
	}
}

void act_apply(struct doc *d, struct act *a) {
	for (size_t i = 0; i < a->n; i++)
		undo_op(d, &a->ops[i], 1);
}

void act_unapply(struct doc *d, struct act *a) {
	for (size_t i = a->n; i-- > 0;)
		undo_op(d, &a->ops[i], 0);
}

int doc_begin(struct doc *d) {
	struct hist *h = &d->hist;

	if (d->act)
		return -2;
	if (h->cap < h->pos + 1) {
		int cap = h->cap ? h->cap * 2 : 64;
		struct act **acts = realloc(h->acts, (size_t)cap * sizeof(*acts));

		if (!acts)
			return -1;
		h->acts = acts;
		h->cap = cap;
	}
	if (!(d->act = calloc(1, sizeof(*d->act))))
		return -1;
	return 0;
}

static int undo_same(const struct tile *a, const struct tile *b) {
	static const uint8_t blank[TILE_PX];

	return a == b || !memcmp(a ? a->px : blank, b ? b->px : blank, TILE_PX);
}

int doc_end(struct doc *d) {
	struct act *a = d->act;
	struct hist *h = &d->hist;
	size_t n = 0;

	if (!a)
		return -2;
	act_seal(d);
	for (size_t i = 0; i < a->n; i++) {
		struct op *o = &a->ops[i];

		if (o->kind == OP_TILE && undo_same(o->p, o->q))
			undo_op_free(o);
		else
			a->ops[n++] = *o;
	}
	a->n = a->sealed = n;
	d->act = NULL;
	if (n == 0) {
		act_free(a);
		return 0;
	}
	for (int i = h->pos; i < h->n; i++)
		act_free(h->acts[i]);
	h->n = h->pos;
	a->serial = ++h->serial;
	h->acts[h->n++] = a;
	h->pos = h->n;
	doc_history(d, h->max);
	return 0;
}

size_t doc_mark(struct doc *d) {
	if (!d->act)
		return 0;
	act_seal(d);
	return d->act->n;
}

int doc_revert_to(struct doc *d, size_t mark) {
	struct act *a = d->act;

	if (!a || mark > a->n)
		return -2;
	for (size_t i = a->n; i-- > mark;) {
		undo_op(d, &a->ops[i], 0);
		undo_op_free(&a->ops[i]);
	}
	a->n = mark;
	if (a->sealed > mark)
		a->sealed = mark;
	if (a->seen)
		memset(a->seen, 0, a->seen_cap * sizeof(*a->seen));
	a->seen_n = 0;
	return 0;
}

int doc_revert(struct doc *d) { return doc_revert_to(d, 0); }

int doc_step(struct doc *d, int kind, int a, int b, void *p, void *q) {
	if (doc_begin(d) < 0)
		return -1;
	if (act_op(d, kind, a, b, p, q) < 0) {
		doc_cancel(d);
		return -1;
	}
	return doc_end(d);
}

void doc_cancel(struct doc *d) {
	if (!d->act)
		return;
	doc_revert(d);
	act_free(d->act);
	d->act = NULL;
}

int doc_undo(struct doc *d) {
	struct hist *h = &d->hist;

	if (d->act)
		return -2;
	if (h->pos == 0)
		return 0;
	act_unapply(d, h->acts[--h->pos]);
	doc_flush(d);
	return 1;
}

int doc_redo(struct doc *d) {
	struct hist *h = &d->hist;

	if (d->act)
		return -2;
	if (h->pos == h->n)
		return 0;
	act_apply(d, h->acts[h->pos++]);
	doc_flush(d);
	return 1;
}

uint32_t doc_version(const struct doc *d) {
	const struct hist *h = &d->hist;

	return h->pos ? h->acts[h->pos - 1]->serial : h->base;
}

void doc_history(struct doc *d, int max) {
	struct hist *h = &d->hist;
	int drop = 0;

	h->max = max < 1 ? 1 : max;
	while (h->n - drop > h->max && drop < h->pos) {
		h->base = h->acts[drop]->serial;
		act_free(h->acts[drop++]);
	}
	if (!drop)
		return;
	memmove(h->acts, h->acts + drop, (size_t)(h->n - drop) * sizeof(*h->acts));
	h->n -= drop;
	h->pos -= drop;
}
