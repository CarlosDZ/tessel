#ifndef TESSEL_REFS_H
#define TESSEL_REFS_H

#include <stddef.h>
#include <stdint.h>

#include "decode.h"

#define REFS_CACHE 4
#define REFS_UNIT 64
#define REFS_ZOOM_MAX (16 * REFS_UNIT)
#define REFS_SIDE 2048

struct ref {
	char *path;
	struct image im;
	void *raw;
	size_t nraw;
	int bad;
	uint32_t serial, used;
};

struct refs {
	struct ref r[REFS_CACHE];
	uint32_t serial, clock;
};

const struct ref *refs_get(const struct refs *c, const char *path);
int refs_put(struct refs *c, const char *path, const void *raw, size_t len,
             const char *keep, char *err);
void refs_clear(struct refs *c);
int refs_fit(int iw, int ih, int bw, int bh);
int refs_zoom_step(int z, int up);
int refs_trace(const struct image *im, int w, int h, uint32_t *out);
int refs_nearest(const uint32_t *argb, int n, uint32_t c);

#endif
