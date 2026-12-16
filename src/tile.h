#ifndef TESSEL_TILE_H
#define TESSEL_TILE_H

#include <stdint.h>

#define TILE_PX 64
#define TILE_ID_NONE UINT32_MAX

struct tile {
	uint32_t refs;
	uint8_t px[TILE_PX];
};

struct tile *tile_new(const uint8_t *px);
struct tile *tile_ref(struct tile *t);
void tile_unref(struct tile *t);
int tile_blank(const uint8_t *px);
void tile_orient(const uint8_t *in, int k, uint8_t *out);

struct tclass {
	uint32_t refs;
	uint32_t hash;
	uint32_t id;
	uint8_t px[TILE_PX];
};

struct tclasses {
	struct tclass **slot;
	uint32_t cap;
	uint32_t n;
};

int tclasses_get(struct tclasses *s, const uint8_t *px, struct tclass **c,
                 int *orient);
void tclasses_put(struct tclasses *s, struct tclass *c);
void tclasses_free(struct tclasses *s);

#endif
