#include "tile.h"

#include <stdlib.h>
#include <string.h>

struct tile *tile_new(const uint8_t *px) {
	struct tile *t = malloc(sizeof(*t));

	if (!t)
		return NULL;
	t->refs = 1;
	if (px)
		memcpy(t->px, px, TILE_PX);
	else
		memset(t->px, 0, TILE_PX);
	return t;
}

struct tile *tile_ref(struct tile *t) {
	if (t)
		t->refs++;
	return t;
}

void tile_unref(struct tile *t) {
	if (t && --t->refs == 0)
		free(t);
}

int tile_blank(const uint8_t *px) {
	for (int i = 0; i < TILE_PX; i++)
		if (px[i])
			return 0;
	return 1;
}

void tile_orient(const uint8_t *in, int k, uint8_t *out) {
	for (int y = 0; y < 8; y++)
		for (int x = 0; x < 8; x++)
			out[y * 8 + x] = in[(k & 2 ? 7 - y : y) * 8 + (k & 1 ? 7 - x : x)];
}

static uint32_t tile_ids;

static uint32_t tclass_hash(const uint8_t *px) {
	uint32_t h = 2166136261u;

	for (int i = 0; i < TILE_PX; i++)
		h = (h ^ px[i]) * 16777619u;
	return h;
}

static int tclasses_grow(struct tclasses *s) {
	uint32_t cap = s->cap ? s->cap * 2 : 256;
	struct tclass **slot = calloc(cap, sizeof(*slot));

	if (!slot)
		return -1;
	for (uint32_t i = 0; i < s->cap; i++) {
		struct tclass *c = s->slot[i];
		uint32_t j;

		if (!c)
			continue;
		for (j = c->hash & (cap - 1); slot[j]; j = (j + 1) & (cap - 1))
			;
		slot[j] = c;
	}
	free(s->slot);
	s->slot = slot;
	s->cap = cap;
	return 0;
}

int tclasses_get(struct tclasses *s, const uint8_t *px, struct tclass **c,
                 int *orient) {
	uint8_t v[4][TILE_PX];
	int best = 0;
	uint32_t h, i;

	for (int k = 0; k < 4; k++) {
		tile_orient(px, k, v[k]);
		if (k && memcmp(v[k], v[best], TILE_PX) < 0)
			best = k;
	}
	if ((s->n + 1) * 2 > s->cap && tclasses_grow(s) < 0)
		return -1;
	h = tclass_hash(v[best]);
	for (i = h & (s->cap - 1); s->slot[i]; i = (i + 1) & (s->cap - 1)) {
		struct tclass *e = s->slot[i];

		if (e->hash == h && !memcmp(e->px, v[best], TILE_PX)) {
			e->refs++;
			*c = e;
			*orient = best;
			return 0;
		}
	}
	if (!(*c = malloc(sizeof(**c))))
		return -1;
	(*c)->refs = 1;
	(*c)->hash = h;
	do
		(*c)->id = ++tile_ids;
	while ((*c)->id == 0 || (*c)->id == TILE_ID_NONE);
	memcpy((*c)->px, v[best], TILE_PX);
	s->slot[i] = *c;
	s->n++;
	*orient = best;
	return 0;
}

void tclasses_put(struct tclasses *s, struct tclass *c) {
	uint32_t i, j, mask = s->cap - 1;

	if (!c || --c->refs)
		return;
	for (i = c->hash & mask; s->slot[i] != c; i = (i + 1) & mask)
		;
	s->slot[i] = NULL;
	for (j = (i + 1) & mask; s->slot[j]; j = (j + 1) & mask) {
		uint32_t home = s->slot[j]->hash & mask;

		if (((j - home) & mask) >= ((j - i) & mask)) {
			s->slot[i] = s->slot[j];
			s->slot[j] = NULL;
			i = j;
		}
	}
	s->n--;
	free(c);
}

void tclasses_free(struct tclasses *s) {
	for (uint32_t i = 0; i < s->cap; i++)
		free(s->slot[i]);
	free(s->slot);
	memset(s, 0, sizeof(*s));
}
