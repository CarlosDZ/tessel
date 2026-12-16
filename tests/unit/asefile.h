#ifndef TESSEL_TEST_ASEFILE_H
#define TESSEL_TEST_ASEFILE_H

#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

#define AF_XFLIP 0x80000000u
#define AF_YFLIP 0x40000000u
#define AF_DFLIP 0x20000000u

struct af_tag {
	int from, to, dir, repeat;
	const char *name;
};

struct af {
	uint8_t *p;
	size_t n, cap;
	size_t frame, chunk;
	uint32_t nchunks;
};

static inline void af_put(struct af *b, const void *s, size_t n) {
	if (b->n + n > b->cap) {
		b->cap = (b->n + n) * 2 + 256;
		if (!(b->p = realloc(b->p, b->cap)))
			abort();
	}
	if (n)
		memcpy(b->p + b->n, s, n);
	b->n += n;
}

static inline void af_u8(struct af *b, uint32_t v) {
	uint8_t q = (uint8_t)v;

	af_put(b, &q, 1);
}

static inline void af_u16(struct af *b, uint32_t v) {
	af_u8(b, v);
	af_u8(b, v >> 8);
}

static inline void af_u32(struct af *b, uint32_t v) {
	af_u16(b, v);
	af_u16(b, v >> 16);
}

static inline void af_zero(struct af *b, size_t n) {
	while (n--)
		af_u8(b, 0);
}

static inline void af_str(struct af *b, const char *s) {
	af_u16(b, (uint32_t)strlen(s));
	af_put(b, s, strlen(s));
}

static inline void af_set32(struct af *b, size_t at, uint32_t v) {
	for (int k = 0; k < 4; k++)
		b->p[at + (size_t)k] = (uint8_t)(v >> (8 * k));
}

static inline void af_header(struct af *b, int frames, int w, int h, int depth,
                             uint32_t flags, int clear) {
	memset(b, 0, sizeof(*b));
	af_u32(b, 0);
	af_u16(b, 0xa5e0);
	af_u16(b, (uint32_t)frames);
	af_u16(b, (uint32_t)w);
	af_u16(b, (uint32_t)h);
	af_u16(b, (uint32_t)depth);
	af_u32(b, flags);
	af_u16(b, 100);
	af_zero(b, 8);
	af_u8(b, (uint32_t)clear);
	af_zero(b, 3);
	af_u16(b, 0);
	af_zero(b, 2 + 4 + 4 + 84);
}

static inline void af_frame(struct af *b, int ms) {
	b->frame = b->n;
	b->nchunks = 0;
	af_u32(b, 0);
	af_u16(b, 0xf1fa);
	af_u16(b, 0);
	af_u16(b, (uint32_t)ms);
	af_zero(b, 2);
	af_u32(b, 0);
}

static inline void af_frame_end(struct af *b) {
	af_set32(b, b->frame, (uint32_t)(b->n - b->frame));
	b->p[b->frame + 6] = (uint8_t)(b->nchunks < 0xffff ? b->nchunks : 0xff);
	b->p[b->frame + 7] =
	    (uint8_t)(b->nchunks < 0xffff ? b->nchunks >> 8 : 0xff);
	af_set32(b, b->frame + 12, b->nchunks);
}

static inline void af_chunk(struct af *b, int type) {
	b->chunk = b->n;
	af_u32(b, 0);
	af_u16(b, (uint32_t)type);
}

static inline void af_chunk_end(struct af *b) {
	af_set32(b, b->chunk, (uint32_t)(b->n - b->chunk));
	b->nchunks++;
}

static inline void af_end(struct af *b) { af_set32(b, 0, (uint32_t)b->n); }

static inline void af_layer(struct af *b, int flags, int type, int level,
                            int blend, int alpha, const char *name,
                            uint32_t set) {
	af_chunk(b, 0x2004);
	af_u16(b, (uint32_t)flags);
	af_u16(b, (uint32_t)type);
	af_u16(b, (uint32_t)level);
	af_zero(b, 4);
	af_u16(b, (uint32_t)blend);
	af_u8(b, (uint32_t)alpha);
	af_zero(b, 3);
	af_str(b, name);
	if (type == 2)
		af_u32(b, set);
	af_chunk_end(b);
}

static inline void af_cel_head(struct af *b, int layer, int x, int y, int alpha,
                               int type, int z) {
	af_chunk(b, 0x2005);
	af_u16(b, (uint32_t)layer);
	af_u16(b, (uint32_t)(uint16_t)x);
	af_u16(b, (uint32_t)(uint16_t)y);
	af_u8(b, (uint32_t)alpha);
	af_u16(b, (uint32_t)type);
	af_u16(b, (uint32_t)(uint16_t)z);
	af_zero(b, 5);
}

static inline void af_deflate(struct af *b, const void *src, size_t n) {
	uLongf len = compressBound((uLong)n);
	uint8_t *z = malloc(len);

	if (!z || compress2(z, &len, src, (uLong)n, 9) != Z_OK)
		abort();
	af_put(b, z, len);
	free(z);
}

static inline void af_cel_full(struct af *b, int layer, int x, int y, int alpha,
                               int z, int w, int h, const void *px, int bpp,
                               int zlib) {
	af_cel_head(b, layer, x, y, alpha, zlib ? 2 : 0, z);
	af_u16(b, (uint32_t)w);
	af_u16(b, (uint32_t)h);
	if (zlib)
		af_deflate(b, px, (size_t)w * (size_t)h * (size_t)bpp);
	else
		af_put(b, px, (size_t)w * (size_t)h * (size_t)bpp);
	af_chunk_end(b);
}

static inline void af_cel(struct af *b, int layer, int x, int y, int w, int h,
                          const void *px, int bpp) {
	af_cel_full(b, layer, x, y, 255, 0, w, h, px, bpp, 1);
}

static inline void af_link(struct af *b, int layer, int frame) {
	af_cel_head(b, layer, 0, 0, 255, 1, 0);
	af_u16(b, (uint32_t)frame);
	af_chunk_end(b);
}

static inline void af_tilemap(struct af *b, int layer, int x, int y, int cw,
                              int ch, const uint32_t *tiles) {
	af_cel_head(b, layer, x, y, 255, 3, 0);
	af_u16(b, (uint32_t)cw);
	af_u16(b, (uint32_t)ch);
	af_u16(b, 32);
	af_u32(b, 0x1fffffff);
	af_u32(b, AF_XFLIP);
	af_u32(b, AF_YFLIP);
	af_u32(b, AF_DFLIP);
	af_zero(b, 10);
	{
		uint8_t *raw = malloc((size_t)cw * (size_t)ch * 4 + 1);

		for (int i = 0; i < cw * ch; i++)
			for (int k = 0; k < 4; k++)
				raw[i * 4 + k] = (uint8_t)(tiles[i] >> (8 * k));
		af_deflate(b, raw, (size_t)cw * (size_t)ch * 4);
		free(raw);
	}
	af_chunk_end(b);
}

static inline void af_pal(struct af *b, int n, const uint32_t *argb) {
	af_chunk(b, 0x2019);
	af_u32(b, (uint32_t)n);
	af_u32(b, 0);
	af_u32(b, (uint32_t)n - 1);
	af_zero(b, 8);
	for (int i = 0; i < n; i++) {
		af_u16(b, i == 1);
		af_u8(b, argb[i] >> 16);
		af_u8(b, argb[i] >> 8);
		af_u8(b, argb[i]);
		af_u8(b, argb[i] >> 24);
		if (i == 1)
			af_str(b, "ink");
	}
	af_chunk_end(b);
}

static inline void af_old_pal(struct af *b, int type, int skip, int n,
                              const uint8_t *rgb) {
	af_chunk(b, type);
	af_u16(b, 1);
	af_u8(b, (uint32_t)skip);
	af_u8(b, (uint32_t)n);
	af_put(b, rgb, (size_t)n * 3);
	af_chunk_end(b);
}

static inline void af_tags(struct af *b, int n, const struct af_tag *t) {
	af_chunk(b, 0x2018);
	af_u16(b, (uint32_t)n);
	af_zero(b, 8);
	for (int i = 0; i < n; i++) {
		af_u16(b, (uint32_t)t[i].from);
		af_u16(b, (uint32_t)t[i].to);
		af_u8(b, (uint32_t)t[i].dir);
		af_u16(b, (uint32_t)t[i].repeat);
		af_zero(b, 6 + 3 + 1);
		af_str(b, t[i].name);
	}
	af_chunk_end(b);
}

static inline void af_tileset(struct af *b, uint32_t id, int n, int tw, int th,
                              const void *px, int bpp) {
	size_t len = (size_t)tw * (size_t)th * (size_t)n * (size_t)bpp, at;

	af_chunk(b, 0x2023);
	af_u32(b, id);
	af_u32(b, 2 | 4);
	af_u32(b, (uint32_t)n);
	af_u16(b, (uint32_t)tw);
	af_u16(b, (uint32_t)th);
	af_u16(b, 1);
	af_zero(b, 14);
	af_str(b, "set");
	at = b->n;
	af_u32(b, 0);
	af_deflate(b, px, len);
	af_set32(b, at, (uint32_t)(b->n - at - 4));
	af_chunk_end(b);
}

#endif
