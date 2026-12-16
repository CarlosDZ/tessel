#include "gif.h"

#define GIF_CODES 4096
#define GIF_SLOTS 8192
#define GIF_BLOCK 255

static const char gif_head[6] = {'G', 'I', 'F', '8', '9', 'a'};
static const char gif_loop[11] = {'N', 'E', 'T', 'S', 'C', 'A',
                                  'P', 'E', '2', '.', '0'};

struct lzw {
	struct bytes *out;
	uint32_t acc;
	int nacc, nblk;
	uint8_t blk[GIF_BLOCK];
	uint32_t key[GIF_SLOTS];
	uint16_t val[GIF_SLOTS];
};

static int gif_bits(int n) {
	int b = 1;

	while ((1 << b) < n)
		b++;
	return b;
}

static void gif_table(struct bytes *b, const uint32_t *pal, int npal,
                      int bits) {
	for (int i = 0; i < 1 << bits; i++) {
		uint32_t c = i < npal ? pal[i] : 0;

		bytes_u8(b, c >> 16 & 0xff);
		bytes_u8(b, c >> 8 & 0xff);
		bytes_u8(b, c & 0xff);
	}
}

static void lzw_byte(struct lzw *z, unsigned v) {
	z->blk[z->nblk++] = (uint8_t)v;
	if (z->nblk == GIF_BLOCK) {
		bytes_u8(z->out, GIF_BLOCK);
		bytes_put(z->out, z->blk, GIF_BLOCK);
		z->nblk = 0;
	}
}

static void lzw_put(struct lzw *z, unsigned code, int bits) {
	z->acc |= (uint32_t)code << z->nacc;
	z->nacc += bits;
	while (z->nacc >= 8) {
		lzw_byte(z, z->acc & 0xff);
		z->acc >>= 8;
		z->nacc -= 8;
	}
}

static int lzw_slot(const struct lzw *z, uint32_t key) {
	uint32_t at = (key * 2654435761u) >> 19;

	while (z->key[at] && z->key[at] != key)
		at = (at + 1) & (GIF_SLOTS - 1);
	return (int)at;
}

static int gif_lzw(struct bytes *out, const uint8_t *px, size_t n, int min) {
	struct lzw *z = calloc(1, sizeof(*z));
	unsigned clear = 1u << min, eoi = clear + 1, next = eoi + 1;
	int bits = min + 1, cur = -1;

	if (!z)
		return -1;
	z->out = out;
	bytes_u8(out, (unsigned)min);
	lzw_put(z, clear, bits);
	for (size_t i = 0; i < n; i++) {
		uint32_t key;
		int at;

		if (cur < 0) {
			cur = px[i];
			continue;
		}
		key = ((uint32_t)cur << 8 | px[i]) + 1;
		at = lzw_slot(z, key);
		if (z->key[at]) {
			cur = z->val[at];
			continue;
		}
		lzw_put(z, (unsigned)cur, bits);
		z->key[at] = key;
		z->val[at] = (uint16_t)next;
		if (next >= 1u << bits)
			bits++;
		if (++next == GIF_CODES) {
			lzw_put(z, clear, bits);
			memset(z->key, 0, sizeof(z->key));
			bits = min + 1;
			next = eoi + 1;
		}
		cur = px[i];
	}
	if (cur >= 0) {
		lzw_put(z, (unsigned)cur, bits);
		if (next == 1u << bits && bits < 12)
			bits++;
	}
	lzw_put(z, eoi, bits);
	if (z->nacc > 0)
		lzw_byte(z, z->acc & 0xff);
	if (z->nblk) {
		bytes_u8(out, (unsigned)z->nblk);
		bytes_put(out, z->blk, (size_t)z->nblk);
	}
	bytes_u8(out, 0);
	free(z);
	return 0;
}

int gif_begin(struct gif *g, int w, int h, const uint32_t *pal, int npal,
              int loop) {
	int bits = npal > 0 ? gif_bits(npal) : 1;

	memset(g, 0, sizeof(*g));
	if (w < 1 || h < 1 || w > 0xffff || h > 0xffff || npal < 0 || npal > 256)
		return -2;
	g->w = w;
	g->h = h;
	g->global = npal > 0;
	g->bits = bits;
	bytes_put(&g->out, gif_head, sizeof(gif_head));
	bytes_le16(&g->out, (unsigned)w);
	bytes_le16(&g->out, (unsigned)h);
	bytes_u8(&g->out, (g->global ? 0x80u : 0) | 0x70u |
	                      (g->global ? (unsigned)bits - 1 : 0));
	bytes_u8(&g->out, 0);
	bytes_u8(&g->out, 0);
	if (g->global)
		gif_table(&g->out, pal, npal, bits);
	if (loop) {
		bytes_u8(&g->out, 0x21);
		bytes_u8(&g->out, 0xff);
		bytes_u8(&g->out, sizeof(gif_loop));
		bytes_put(&g->out, gif_loop, sizeof(gif_loop));
		bytes_u8(&g->out, 3);
		bytes_u8(&g->out, 1);
		bytes_le16(&g->out, 0);
		bytes_u8(&g->out, 0);
	}
	return g->out.failed ? -1 : 0;
}

int gif_frame(struct gif *g, const uint8_t *idx, const uint32_t *pal, int npal,
              int transparent, int ms) {
	int bits = npal > 0 ? gif_bits(npal) : 1, cs = (ms + 5) / 10;

	if (npal < 0 || npal > 256 || (!g->global && npal == 0))
		return -2;
	bytes_u8(&g->out, 0x21);
	bytes_u8(&g->out, 0xf9);
	bytes_u8(&g->out, 4);
	bytes_u8(&g->out, 2u << 2 | (transparent >= 0 ? 1u : 0));
	bytes_le16(&g->out, (unsigned)(cs < 2 ? 2 : cs > 0xffff ? 0xffff : cs));
	bytes_u8(&g->out, transparent >= 0 ? (unsigned)transparent : 0);
	bytes_u8(&g->out, 0);
	bytes_u8(&g->out, 0x2c);
	bytes_le16(&g->out, 0);
	bytes_le16(&g->out, 0);
	bytes_le16(&g->out, (unsigned)g->w);
	bytes_le16(&g->out, (unsigned)g->h);
	bytes_u8(&g->out, npal > 0 ? 0x80u | ((unsigned)bits - 1) : 0);
	if (npal > 0)
		gif_table(&g->out, pal, npal, bits);
	else
		bits = g->bits;
	if (g->out.failed || gif_lzw(&g->out, idx, (size_t)g->w * (size_t)g->h,
	                             bits < 2 ? 2 : bits) < 0)
		return -1;
	return g->out.failed ? -1 : 0;
}

int gif_end(struct gif *g, void **out, size_t *len) {
	*out = NULL;
	*len = 0;
	bytes_u8(&g->out, 0x3b);
	if (g->out.failed)
		return -1;
	*out = g->out.p;
	*len = g->out.n;
	memset(&g->out, 0, sizeof(g->out));
	return 0;
}

void gif_free(struct gif *g) { bytes_free(&g->out); }
