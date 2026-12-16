#ifndef TESSEL_BYTES_H
#define TESSEL_BYTES_H

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

struct bytes {
	uint8_t *p;
	size_t n, cap;
	int failed;
};

static inline uint8_t *bytes_grow(struct bytes *b, size_t n) {
	size_t cap = b->cap ? b->cap : 4096;
	uint8_t *p;

	if (b->failed)
		return NULL;
	while (cap - b->n < n) {
		if (cap > SIZE_MAX / 2) {
			b->failed = 1;
			return NULL;
		}
		cap *= 2;
	}
	if (cap != b->cap) {
		if (!(p = realloc(b->p, cap))) {
			b->failed = 1;
			return NULL;
		}
		b->p = p;
		b->cap = cap;
	}
	b->n += n;
	return b->p + b->n - n;
}

static inline void bytes_put(struct bytes *b, const void *p, size_t n) {
	uint8_t *d = bytes_grow(b, n);

	if (d && n)
		memcpy(d, p, n);
}

static inline void bytes_u8(struct bytes *b, unsigned v) {
	uint8_t *d = bytes_grow(b, 1);

	if (d)
		d[0] = (uint8_t)v;
}

static inline void bytes_le16(struct bytes *b, unsigned v) {
	uint8_t *d = bytes_grow(b, 2);

	if (d) {
		d[0] = (uint8_t)v;
		d[1] = (uint8_t)(v >> 8);
	}
}

static inline void bytes_set_be32(uint8_t *d, uint32_t v) {
	d[0] = (uint8_t)(v >> 24);
	d[1] = (uint8_t)(v >> 16);
	d[2] = (uint8_t)(v >> 8);
	d[3] = (uint8_t)v;
}

static inline void bytes_be32(struct bytes *b, uint32_t v) {
	uint8_t *d = bytes_grow(b, 4);

	if (d)
		bytes_set_be32(d, v);
}

static inline void bytes_free(struct bytes *b) {
	free(b->p);
	memset(b, 0, sizeof(*b));
}

#endif
