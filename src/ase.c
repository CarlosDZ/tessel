#include "ase.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

#include "import.h"
#include "text.h"
#include "tile.h"

#define ASE_HEADER 128
#define ASE_FRAME_HEADER 16
#define ASE_MAGIC 0xa5e0u
#define ASE_FRAME_MAGIC 0xf1fau
#define ASE_LAYERS_MAX 4096
#define ASE_DEPTH 256
#define ASE_TILESETS_MAX 256

enum { ASE_INDEXED = 8, ASE_GRAY = 16, ASE_RGBA = 32 };

enum {
	ASE_OLD_PAL = 0x0004,
	ASE_OLD_PAL64 = 0x0011,
	ASE_LAYER = 0x2004,
	ASE_CEL = 0x2005,
	ASE_TAGS = 0x2018,
	ASE_PAL = 0x2019,
	ASE_TILESET = 0x2023
};

enum { ASE_VISIBLE = 1, ASE_EDITABLE = 2, ASE_BACK = 8, ASE_REFERENCE = 64 };
enum { ASE_IMAGE, ASE_GROUP, ASE_TILEMAP };
enum { ASE_RAW, ASE_LINKED, ASE_PIXELS, ASE_TILES };
enum { ASE_FORWARD, ASE_REVERSE, ASE_PINGPONG, ASE_PINGPONG_REVERSE };

struct cur {
	const uint8_t *p;
	size_t n;
	int bad;
};

struct ase_layer {
	int to, back, tilemap;
	uint32_t set;
	unsigned flags;
	char name[DOC_LABEL + 1];
};

struct ase_tag {
	int from, to, dir, repeat;
	char name[TTOA_NAME_MAX + 1];
};

struct ase_set {
	uint32_t id;
	uint32_t n;
	int tw, th;
	uint8_t *px;
};

struct ase {
	const uint8_t *p;
	size_t len;
	int w, h, depth, bpp, flags, nframes, clear, pass, why;
	struct ase_layer *layers;
	int nlayers, cap_layers, nout;
	uint8_t hide[ASE_DEPTH];
	struct ase_tag tags[TTOA_ANIMS_MAX];
	int ntags;
	struct ase_set sets[ASE_TILESETS_MAX];
	int nsets, external;
	size_t set_bytes;
	uint32_t pal[256], seed[256];
	int npal, nseed, newpal;
	uint16_t *ms;
	struct import_pal *used;
	uint8_t remap[TTOAP_PALETTE_MAX];
	struct tile ***cel;
	int cols, ncells;
	size_t slots;
	uint8_t *canvas, *row;
	size_t cap_row;
	int *seq;
	int nseq, cap_seq;
};

static const uint8_t *cur_take(struct cur *c, size_t n) {
	const uint8_t *q = c->p;

	if (c->bad || n > c->n) {
		c->bad = 1;
		c->n = 0;
		return NULL;
	}
	c->p += n;
	c->n -= n;
	return q;
}

static uint32_t cur_u8(struct cur *c) {
	const uint8_t *q = cur_take(c, 1);

	return q ? q[0] : 0;
}

static uint32_t cur_u16(struct cur *c) {
	const uint8_t *q = cur_take(c, 2);

	return q ? (uint32_t)q[0] | (uint32_t)q[1] << 8 : 0;
}

static uint32_t cur_u32(struct cur *c) {
	const uint8_t *q = cur_take(c, 4);

	return q ? (uint32_t)q[0] | (uint32_t)q[1] << 8 | (uint32_t)q[2] << 16 |
	               (uint32_t)q[3] << 24
	         : 0;
}

static int cur_s16(struct cur *c) {
	uint32_t v = cur_u16(c);

	return v >= 0x8000 ? (int)v - 0x10000 : (int)v;
}

static const uint8_t *cur_str(struct cur *c, size_t *n) {
	const uint8_t *q;

	*n = cur_u16(c);
	if (!(q = cur_take(c, *n)))
		*n = 0;
	return q;
}

static int ase_fail(struct ase *r, int why) {
	if (!r->why)
		r->why = why;
	return -2;
}

int ase_is(const void *data, size_t len) {
	const uint8_t *p = data;

	return len >= ASE_HEADER && p[4] == (ASE_MAGIC & 0xff) &&
	       p[5] == ASE_MAGIC >> 8;
}

static uint32_t ase_argb(const struct ase *r, const uint8_t *q, int back) {
	uint32_t c;

	if (r->depth == ASE_RGBA)
		c = (uint32_t)q[3] << 24 | (uint32_t)q[0] << 16 | (uint32_t)q[1] << 8 |
		    q[2];
	else if (r->depth == ASE_GRAY)
		c = (uint32_t)q[1] << 24 | q[0] * 0x010101u;
	else if (q[0] == r->clear && !back)
		return 0;
	else
		c = r->pal[q[0]];
	return c >> 24 ? c : 0;
}

static int ase_put(struct ase *r, int x, int y, uint32_t c) {
	int v;

	if (r->pass == 0)
		return import_pal_add(r->used, c) < 0 ? ase_fail(r, IMPORT_COLORS) : 0;
	v = import_pal_get(r->used, c);
	r->canvas[(size_t)y * (size_t)r->w + (size_t)x] = v > 0 ? r->remap[v] : 0;
	return 0;
}

static void ase_palette_reset(struct ase *r) {
	for (int i = 0; i < 256; i++)
		r->pal[i] = 0xff000000u;
	r->npal = 0;
	r->newpal = 0;
}

static int ase_old_pal(struct ase *r, struct cur *c, int six) {
	uint32_t packets = cur_u16(c);
	long at = 0;

	for (uint32_t i = 0; i < packets && !c->bad; i++) {
		uint32_t n;

		at += cur_u8(c);
		n = cur_u8(c);
		for (n = n ? n : 256; n > 0 && !c->bad; n--, at++) {
			uint32_t v[3];

			for (int k = 0; k < 3; k++) {
				v[k] = cur_u8(c);
				if (six)
					v[k] = (v[k] & 63) << 2 | (v[k] & 63) >> 4;
			}
			if (at < 256 && !r->newpal && !c->bad) {
				r->pal[at] = 0xff000000u | v[0] << 16 | v[1] << 8 | v[2];
				r->npal = at >= r->npal ? (int)at + 1 : r->npal;
			}
		}
	}
	return c->bad ? ase_fail(r, IMPORT_BROKEN) : 0;
}

static int ase_new_pal(struct ase *r, struct cur *c) {
	uint32_t size = cur_u32(c), from = cur_u32(c), to = cur_u32(c);

	cur_take(c, 8);
	if (c->bad || from > to || to >= size)
		return ase_fail(r, IMPORT_BROKEN);
	r->newpal = 1;
	r->npal = size > 256 ? 256 : (int)size;
	for (uint64_t i = from; i <= to && !c->bad; i++) {
		uint32_t fl = cur_u16(c), red = cur_u8(c), green = cur_u8(c),
		         blue = cur_u8(c), alpha = cur_u8(c);
		size_t n;

		if (fl & 1)
			cur_str(c, &n);
		if (i < 256 && !c->bad)
			r->pal[i] = alpha << 24 | red << 16 | green << 8 | blue;
	}
	return c->bad ? ase_fail(r, IMPORT_BROKEN) : 0;
}

static void ase_label(const uint8_t *s, size_t n, char *out) {
	for (size_t k = n > DOC_LABEL ? DOC_LABEL : n; k > 0; k--) {
		memcpy(out, s, k);
		out[k] = 0;
		if (doc_label_ok(out))
			return;
	}
	out[0] = 0;
}

static int ase_layer(struct ase *r, struct cur *c) {
	uint32_t fl = cur_u16(c), type = cur_u16(c), level = cur_u16(c), blend,
	         alpha, set = 0;
	struct ase_layer *ly;
	const uint8_t *name;
	size_t nn;
	int hidden;

	cur_take(c, 4);
	blend = cur_u16(c);
	alpha = cur_u8(c);
	cur_take(c, 3);
	name = cur_str(c, &nn);
	if (type == ASE_TILEMAP)
		set = cur_u32(c);
	if (c->bad || type > ASE_TILEMAP || level >= ASE_DEPTH)
		return ase_fail(r, IMPORT_BROKEN);
	if (r->nlayers == ASE_LAYERS_MAX)
		return ase_fail(r, IMPORT_SIZE);
	if (r->nlayers == r->cap_layers) {
		int cap = r->cap_layers ? 2 * r->cap_layers : 16;
		void *p = realloc(r->layers, (size_t)cap * sizeof(*r->layers));

		if (!p)
			return -1;
		r->layers = p;
		r->cap_layers = cap;
	}
	ly = &r->layers[r->nlayers++];
	memset(ly, 0, sizeof(*ly));
	ly->to = -1;
	hidden = !(fl & ASE_VISIBLE) || (level > 0 && r->hide[level - 1]);
	if (type == ASE_GROUP) {
		r->hide[level] = (uint8_t)hidden;
		if (r->flags & 2 && (blend || alpha < 255))
			return ase_fail(r, blend ? IMPORT_BLEND : IMPORT_OPACITY);
		return 0;
	}
	if (fl & ASE_REFERENCE)
		return 0;
	if (blend)
		return ase_fail(r, IMPORT_BLEND);
	if (r->flags & 1 && alpha < 255)
		return ase_fail(r, IMPORT_OPACITY);
	if (r->nout == TTOAP_LAYERS_MAX)
		return ase_fail(r, IMPORT_SIZE);
	ly->to = r->nout++;
	ly->back = !!(fl & ASE_BACK);
	ly->tilemap = type == ASE_TILEMAP;
	ly->set = set;
	ly->flags =
	    (hidden ? DOC_HIDDEN : 0) | (fl & ASE_EDITABLE ? 0 : DOC_LOCKED);
	ase_label(name, nn, ly->name);
	return 0;
}

static int ase_tags(struct ase *r, struct cur *c) {
	uint32_t n = cur_u16(c);

	cur_take(c, 8);
	for (uint32_t i = 0; i < n && !c->bad; i++) {
		uint32_t from = cur_u16(c), to = cur_u16(c), dir = cur_u8(c),
		         repeat = cur_u16(c);
		struct ase_tag *t;
		const char *name;
		size_t nn;

		cur_take(c, 10);
		name = (const char *)cur_str(c, &nn);
		if (c->bad || from > to || (int)to >= r->nframes ||
		    dir > ASE_PINGPONG_REVERSE)
			return ase_fail(r, IMPORT_BROKEN);
		if (r->ntags == TTOA_ANIMS_MAX)
			return ase_fail(r, IMPORT_SIZE);
		t = &r->tags[r->ntags++];
		t->from = (int)from;
		t->to = (int)to;
		t->dir = (int)dir;
		t->repeat = (int)repeat;
		import_clean(name ? name : "", nn, t->name, sizeof(t->name));
	}
	return c->bad ? ase_fail(r, IMPORT_BROKEN) : 0;
}

static int ase_tileset(struct ase *r, struct cur *c) {
	uint32_t id = cur_u32(c), fl = cur_u32(c), n = cur_u32(c), tw = cur_u16(c),
	         th = cur_u16(c), len;
	const uint8_t *data;
	struct ase_set *s;
	uint64_t bytes;
	uLongf got;
	size_t nn;

	cur_take(c, 16);
	cur_str(c, &nn);
	if (fl & 1)
		cur_take(c, 8);
	if (c->bad)
		return ase_fail(r, IMPORT_BROKEN);
	if (!(fl & 2)) {
		r->external = 1;
		return 0;
	}
	len = cur_u32(c);
	data = cur_take(c, len);
	if (c->bad || !tw || !th)
		return ase_fail(r, IMPORT_BROKEN);
	bytes = (uint64_t)tw * th * n * (uint64_t)r->bpp;
	if (r->nsets == ASE_TILESETS_MAX ||
	    bytes > ASE_TILESETS_BYTES - r->set_bytes)
		return ase_fail(r, IMPORT_SIZE);
	s = &r->sets[r->nsets];
	*s = (struct ase_set){id, n, (int)tw, (int)th, NULL};
	if (bytes && !(s->px = malloc((size_t)bytes)))
		return -1;
	r->nsets++;
	r->set_bytes += (size_t)bytes;
	got = (uLongf)bytes;
	if (bytes && (uncompress(s->px, &got, data, len) != Z_OK || got != bytes))
		return ase_fail(r, IMPORT_BROKEN);
	return 0;
}

struct ase_rows {
	z_stream z;
	int zlib;
	struct cur raw;
};

static int ase_rows_init(struct ase_rows *s, struct cur *c, int zlib) {
	memset(s, 0, sizeof(*s));
	s->raw = *c;
	if (!(s->zlib = zlib))
		return 0;
	s->z.next_in = (Bytef *)(uintptr_t)c->p;
	s->z.avail_in = (uInt)(c->n > UINT32_MAX ? UINT32_MAX : c->n);
	if (inflateInit(&s->z) != Z_OK) {
		s->zlib = 0;
		return -1;
	}
	return 0;
}

static int ase_rows_next(struct ase *r, struct ase_rows *s, size_t n) {
	const uint8_t *q;

	if (!s->zlib) {
		if (!(q = cur_take(&s->raw, n)))
			return ase_fail(r, IMPORT_BROKEN);
		memcpy(r->row, q, n);
		return 0;
	}
	s->z.next_out = r->row;
	s->z.avail_out = (uInt)n;
	while (s->z.avail_out) {
		int rc = inflate(&s->z, Z_NO_FLUSH);

		if (rc == Z_MEM_ERROR)
			return -1;
		if (rc == Z_STREAM_END && s->z.avail_out)
			return ase_fail(r, IMPORT_BROKEN);
		if (rc != Z_OK && rc != Z_STREAM_END)
			return ase_fail(r, IMPORT_BROKEN);
	}
	return 0;
}

static void ase_rows_end(struct ase_rows *s) {
	if (s->zlib)
		inflateEnd(&s->z);
}

static int ase_row_room(struct ase *r, size_t n) {
	uint8_t *p;

	if (n <= r->cap_row)
		return 0;
	if (!(p = realloc(r->row, n)))
		return -1;
	r->row = p;
	r->cap_row = n;
	return 0;
}

static int ase_image(struct ase *r, const struct ase_layer *ly, struct cur *c,
                     int x, int y, int zlib) {
	uint32_t w = cur_u16(c), h = cur_u16(c);
	struct ase_rows s;
	size_t n = (size_t)w * (size_t)r->bpp;
	int rc;

	if (c->bad)
		return ase_fail(r, IMPORT_BROKEN);
	if ((rc = ase_row_room(r, n ? n : 1)) < 0 ||
	    (rc = ase_rows_init(&s, c, zlib)) < 0)
		return rc;
	for (uint32_t yy = 0; yy < h && y + (int)yy < r->h && rc == 0; yy++) {
		int py = y + (int)yy;

		if ((rc = ase_rows_next(r, &s, n)) < 0 || py < 0)
			continue;
		for (int xx = x < 0 ? -x : 0; xx < (int)w && x + xx < r->w && !rc; xx++)
			rc = ase_put(
			    r, x + xx, py,
			    ase_argb(r, r->row + (size_t)xx * (size_t)r->bpp, ly->back));
	}
	ase_rows_end(&s);
	return rc;
}

static const struct ase_set *ase_set(const struct ase *r, uint32_t id) {
	for (int i = 0; i < r->nsets; i++)
		if (r->sets[i].id == id)
			return &r->sets[i];
	return NULL;
}

static uint32_t ase_tile(const uint8_t *q, int tb) {
	uint32_t v = 0;

	for (int k = tb - 1; k >= 0; k--)
		v = v << 8 | q[k];
	return v;
}

static int ase_tile_row(struct ase *r, const struct ase_set *s, uint32_t cw,
                        int tb, const uint32_t *mask, int x, int y) {
	for (int yy = 0; yy < s->th; yy++) {
		int py = y + yy;

		if (py < 0 || py >= r->h)
			continue;
		for (uint32_t tx = 0; tx < cw; tx++) {
			uint32_t v = ase_tile(r->row + (size_t)tx * (size_t)tb, tb);
			uint32_t id = v & mask[0];
			int xf = !!(v & mask[1]), yf = !!(v & mask[2]),
			    df = !!(v & mask[3]);
			int side = s->tw < s->th ? s->tw : s->th;

			if (id >= s->n)
				continue;
			for (int xx = 0; xx < s->tw; xx++) {
				int px = x + (int)tx * s->tw + xx, sx, sy, t, rc;

				if (px < 0 || px >= r->w)
					continue;
				sx = xf ? s->tw - 1 - xx : xx;
				sy = yf ? s->th - 1 - yy : yy;
				if (df) {
					t = sx;
					sx = sy;
					sy = t;
					if (sx >= side || sy >= side)
						continue;
				}
				rc = ase_put(r, px, py,
				             ase_argb(r,
				                      s->px + (((size_t)id * (size_t)s->th +
				                                (size_t)sy) *
				                                   (size_t)s->tw +
				                               (size_t)sx) *
				                                  (size_t)r->bpp,
				                      0));
				if (rc < 0)
					return rc;
			}
		}
	}
	return 0;
}

static int ase_tilemap(struct ase *r, const struct ase_layer *ly, struct cur *c,
                       int x, int y) {
	uint32_t cw = cur_u16(c), ch = cur_u16(c), bits = cur_u16(c), mask[4];
	const struct ase_set *s;
	struct ase_rows rows;
	int tb = (int)bits / 8, rc;

	for (int k = 0; k < 4; k++)
		mask[k] = cur_u32(c);
	cur_take(c, 10);
	if (c->bad || (bits != 8 && bits != 16 && bits != 32))
		return ase_fail(r, IMPORT_BROKEN);
	if (!(s = ase_set(r, ly->set)))
		return ase_fail(r, r->external ? IMPORT_EXTERNAL : IMPORT_BROKEN);
	if ((rc = ase_row_room(r, cw ? (size_t)cw * (size_t)tb : 1)) < 0 ||
	    (rc = ase_rows_init(&rows, c, 1)) < 0)
		return rc;
	for (uint32_t ty = 0; ty < ch && rc == 0; ty++) {
		int top = y + (int)ty * s->th;

		if (top >= r->h)
			break;
		if ((rc = ase_rows_next(r, &rows, (size_t)cw * (size_t)tb)) == 0 &&
		    top + s->th > 0)
			rc = ase_tile_row(r, s, cw, tb, mask, x, top);
	}
	ase_rows_end(&rows);
	return rc;
}

static struct tile ***ase_slot(struct ase *r, int f, int l) {
	return &r->cel[(size_t)f * (size_t)r->nout + (size_t)l];
}

static int ase_count(struct ase *r) {
	if (++r->slots > ASE_CELLS_MAX / (size_t)r->ncells)
		return ase_fail(r, IMPORT_SIZE);
	return 0;
}

static int ase_share(struct tile ***to, struct tile **from, int ncells) {
	if (!(*to = calloc((size_t)ncells, sizeof(**to))))
		return -1;
	for (int i = 0; i < ncells; i++)
		if (from[i])
			(*to)[i] = tile_ref(from[i]);
	return 0;
}

static int ase_link(struct ase *r, int f, int l, uint32_t g) {
	struct tile **from = *ase_slot(r, (int)g, l);

	if (!from)
		return 0;
	if (ase_count(r) < 0)
		return -2;
	return ase_share(ase_slot(r, f, l), from, r->ncells);
}

static int ase_keep(struct ase *r, int f, int l, struct rect b) {
	struct doc d = {0};
	int rc;

	d.w = r->w;
	d.h = r->h;
	d.cols = r->cols;
	d.ncells = r->ncells;
	d.nlayers = r->nout;
	d.cel = r->cel;
	rc = import_cel(&d, f, l, r->canvas, (size_t)r->w, b);
	if (rc == 0 && *ase_slot(r, f, l))
		rc = ase_count(r);
	for (int y = b.y; y < b.y + b.h; y++)
		memset(r->canvas + (size_t)y * (size_t)r->w + (size_t)b.x, 0,
		       (size_t)b.w);
	return rc;
}

static struct rect ase_clip(const struct ase *r, int x, int y, uint64_t w,
                            uint64_t h) {
	int64_t x0 = x < 0 ? 0 : x, y0 = y < 0 ? 0 : y;
	int64_t x1 = (int64_t)x + (int64_t)w, y1 = (int64_t)y + (int64_t)h;

	x1 = x1 > r->w ? r->w : x1;
	y1 = y1 > r->h ? r->h : y1;
	if (x1 <= x0 || y1 <= y0)
		return (struct rect){0, 0, 0, 0};
	return (struct rect){(int)x0, (int)y0, (int)(x1 - x0), (int)(y1 - y0)};
}

static int ase_cel(struct ase *r, int f, struct cur *c) {
	uint32_t li = cur_u16(c), alpha, type;
	int x = cur_s16(c), y = cur_s16(c), z, rc;
	const struct ase_layer *ly;
	struct cur peek;

	alpha = cur_u8(c);
	type = cur_u16(c);
	z = cur_s16(c);
	cur_take(c, 5);
	if (c->bad || li >= (uint32_t)r->nlayers || type > ASE_TILES)
		return ase_fail(r, IMPORT_BROKEN);
	ly = &r->layers[li];
	if (ly->to < 0)
		return 0;
	if (alpha < 255)
		return ase_fail(r, IMPORT_OPACITY);
	if (z)
		return ase_fail(r, IMPORT_ORDER);
	if ((type == ASE_TILES) != ly->tilemap && type != ASE_LINKED)
		return ase_fail(r, IMPORT_BROKEN);
	if (r->pass && *ase_slot(r, f, ly->to))
		return ase_fail(r, IMPORT_BROKEN);
	if (type == ASE_LINKED) {
		uint32_t g = cur_u16(c);

		if (c->bad || g >= (uint32_t)f)
			return ase_fail(r, IMPORT_BROKEN);
		return r->pass ? ase_link(r, f, ly->to, g) : 0;
	}
	peek = *c;
	if (type == ASE_TILES) {
		uint32_t cw = cur_u16(&peek), ch = cur_u16(&peek);
		const struct ase_set *s = ase_set(r, ly->set);

		rc = ase_tilemap(r, ly, c, x, y);
		if (rc == 0 && r->pass)
			rc = ase_keep(r, f, ly->to,
			              ase_clip(r, x, y, (uint64_t)cw * (uint64_t)s->tw,
			                       (uint64_t)ch * (uint64_t)s->th));
		return rc;
	}
	{
		uint32_t w = cur_u16(&peek), h = cur_u16(&peek);

		rc = ase_image(r, ly, c, x, y, type == ASE_PIXELS);
		if (rc == 0 && r->pass)
			rc = ase_keep(r, f, ly->to, ase_clip(r, x, y, w, h));
	}
	return rc;
}

static int ase_chunk(struct ase *r, int f, uint32_t type, struct cur *c) {
	switch (type) {
	case ASE_OLD_PAL:
	case ASE_OLD_PAL64:
		return ase_old_pal(r, c, type == ASE_OLD_PAL64);
	case ASE_PAL:
		return ase_new_pal(r, c);
	case ASE_LAYER:
		return r->pass ? 0 : ase_layer(r, c);
	case ASE_CEL:
		return ase_cel(r, f, c);
	case ASE_TAGS:
		return r->pass ? 0 : ase_tags(r, c);
	case ASE_TILESET:
		return r->pass ? 0 : ase_tileset(r, c);
	}
	return 0;
}

static void ase_seed(struct ase *r) {
	r->nseed = 0;
	for (int i = 0; i < r->npal; i++)
		if (r->depth != ASE_INDEXED || i != r->clear)
			r->seed[r->nseed++] = r->pal[i];
}

static int ase_walk(struct ase *r) {
	struct cur f = {r->p + ASE_HEADER, r->len - ASE_HEADER, 0};
	int rc;

	ase_palette_reset(r);
	for (int fr = 0; fr < r->nframes; fr++) {
		uint32_t size = cur_u32(&f), magic = cur_u16(&f), old = cur_u16(&f),
		         ms = cur_u16(&f), n;
		struct cur body;

		cur_take(&f, 2);
		n = cur_u32(&f);
		if (f.bad || magic != ASE_FRAME_MAGIC || size < ASE_FRAME_HEADER ||
		    size - ASE_FRAME_HEADER > f.n)
			return ase_fail(r, IMPORT_BROKEN);
		body = (struct cur){f.p, size - ASE_FRAME_HEADER, 0};
		cur_take(&f, size - ASE_FRAME_HEADER);
		r->ms[fr] = (uint16_t)(ms ? ms : DOC_FRAME_MS);
		n = n ? n : old;
		for (uint32_t k = 0; k < n; k++) {
			uint32_t cs = cur_u32(&body), type = cur_u16(&body);
			struct cur ch;

			if (body.bad || cs < 6 || cs - 6 > body.n)
				return ase_fail(r, IMPORT_BROKEN);
			ch = (struct cur){body.p, cs - 6, 0};
			cur_take(&body, cs - 6);
			if ((rc = ase_chunk(r, fr, type, &ch)) < 0)
				return rc;
		}
		if (fr == 0 && r->pass == 0)
			ase_seed(r);
	}
	return 0;
}

static int ase_push(struct ase *r, int g) {
	if (r->nseq == TTOA_FRAMES_MAX - 1)
		return ase_fail(r, IMPORT_SIZE);
	if (r->nseq == r->cap_seq) {
		int cap = r->cap_seq ? 2 * r->cap_seq : 64;
		int *p = realloc(r->seq, (size_t)cap * sizeof(*p));

		if (!p)
			return -1;
		r->seq = p;
		r->cap_seq = cap;
	}
	r->seq[r->nseq++] = g;
	return 0;
}

static int ase_tag_frames(struct ase *r, const struct ase_tag *t) {
	int n = t->to - t->from + 1, pp = t->dir >= ASE_PINGPONG;
	int rev = t->dir == ASE_REVERSE || t->dir == ASE_PINGPONG_REVERSE;
	int passes = t->repeat ? t->repeat : pp ? 2 : 1, rc;

	for (int p = 0; p < passes; p++) {
		int back = rev ^ (pp && p % 2);
		int skip = pp && !t->repeat && p == 1;

		for (int k = pp && p > 0; k < n - skip; k++)
			if ((rc = ase_push(r, back ? t->to - k : t->from + k)) < 0)
				return rc;
	}
	return 0;
}

static int ase_taken(const struct doc *d, int upto, const char *name) {
	for (int i = 0; i < upto; i++)
		if (!strcmp(d->anims[i].name, name))
			return 1;
	return 0;
}

static void ase_unique(const struct doc *d, int upto, char *name) {
	char base[TTOA_NAME_MAX + 1];

	snprintf(base, sizeof(base), "%s", name);
	for (int k = 2; ase_taken(d, upto, name); k++) {
		char tail[16];
		int nt = snprintf(tail, sizeof(tail), "-%d", k);

		snprintf(name, TTOA_NAME_MAX + 1, "%.*s%s", TTOA_NAME_MAX - nt, base,
		         tail);
	}
}

static int ase_build(struct ase *r, const char *layer, const char *anim,
                     struct doc **out) {
	int *ends = calloc((size_t)(r->ntags ? r->ntags : 1), sizeof(*ends));
	int nout = r->nout ? r->nout : 1, nf, rc = 0;
	struct doc *d = NULL;
	size_t slots = 0;

	if (!ends)
		return -1;
	if (!r->ntags && r->nframes > 1) {
		r->tags[0] = (struct ase_tag){0, r->nframes - 1, ASE_FORWARD, 0, ""};
		snprintf(r->tags[0].name, sizeof(r->tags[0].name), "%s", anim);
		r->ntags = 1;
	}
	for (int i = 0; i < r->ntags && rc == 0; i++) {
		rc = ase_tag_frames(r, &r->tags[i]);
		ends[i] = r->nseq;
	}
	nf = r->nseq + 1;
	if (rc == 0 && (uint64_t)nf * (uint64_t)r->ncells > (uint64_t)ASE_CELLS_MAX)
		rc = ase_fail(r, IMPORT_SIZE);
	for (int k = 0; k < nf && rc == 0 && r->nout; k++)
		for (int l = 0; l < r->nout; l++)
			slots += *ase_slot(r, k ? r->seq[k - 1] : 0, l) != NULL;
	if (rc == 0 && slots > ASE_CELLS_MAX / (size_t)r->ncells)
		rc = ase_fail(r, IMPORT_SIZE);
	if (rc == 0)
		rc = doc_alloc(&d, r->w, r->h, nout, nf);
	if (rc == 0 && r->ntags)
		rc = doc_reserve_anims(d);
	for (int l = 0; l < r->nlayers && rc == 0; l++) {
		const struct ase_layer *ly = &r->layers[l];
		struct doc_layer *dl;
		char num[16];
		const char *args[1] = {num};

		if (ly->to < 0)
			continue;
		dl = &d->layers[nout - 1 - ly->to];
		dl->flags = ly->flags;
		snprintf(dl->name, sizeof(dl->name), "%s", ly->name);
		snprintf(num, sizeof(num), "%d", ly->to + 1);
		if (!dl->name[0])
			text_fill(dl->name, sizeof(dl->name), layer, args, 1);
	}
	if (rc == 0 && !r->nout)
		text_fill(d->layers[0].name, sizeof(d->layers[0].name), layer,
		          (const char *const[]){"1"}, 1);
	for (int i = 0; i < r->ntags && rc == 0; i++) {
		struct doc_anim *a = &d->anims[i];

		snprintf(a->name, sizeof(a->name), "%s", r->tags[i].name);
		ase_unique(d, i, a->name);
		a->loop = r->tags[i].repeat == 0;
		a->first = 1 + (i ? ends[i - 1] : 0);
		a->n = ends[i] - (i ? ends[i - 1] : 0);
		d->nanims = i + 1;
	}
	for (int k = 0; k < nf && rc == 0; k++) {
		int g = k ? r->seq[k - 1] : 0;

		d->frames[k].duration = k ? r->ms[g] : 0;
		for (int l = 0; l < r->nout && rc == 0; l++) {
			struct tile **from = *ase_slot(r, g, l);

			if (from)
				rc = ase_share(
				    &d->cel[(size_t)k * (size_t)nout + (size_t)(nout - 1 - l)],
				    from, r->ncells);
		}
	}
	free(ends);
	if (rc == 0) {
		import_pal_doc(r->used + 1, d);
		doc_touch_all(d);
		rc = doc_flush(d);
	}
	if (rc < 0) {
		doc_free(d);
		return rc;
	}
	*out = d;
	return 0;
}

static void ase_free(struct ase *r) {
	if (r->cel)
		for (size_t i = 0; i < (size_t)r->nframes * (size_t)r->nout; i++) {
			if (!r->cel[i])
				continue;
			for (int k = 0; k < r->ncells; k++)
				if (r->cel[i][k])
					tile_unref(r->cel[i][k]);
			free(r->cel[i]);
		}
	for (int i = 0; i < r->nsets; i++)
		free(r->sets[i].px);
	free(r->cel);
	free(r->layers);
	free(r->ms);
	free(r->used);
	free(r->canvas);
	free(r->row);
	free(r->seq);
}

static int ase_header(struct ase *r) {
	struct cur c = {r->p, r->len, 0};

	if (!ase_is(r->p, r->len))
		return ase_fail(r, IMPORT_BROKEN);
	cur_take(&c, 6);
	r->nframes = (int)cur_u16(&c);
	r->w = (int)cur_u16(&c);
	r->h = (int)cur_u16(&c);
	r->depth = (int)cur_u16(&c);
	r->flags = (int)cur_u32(&c);
	cur_take(&c, 10);
	r->clear = (int)cur_u8(&c);
	if (r->nframes < 1 || r->w < 1 || r->h < 1 ||
	    (r->depth != ASE_INDEXED && r->depth != ASE_GRAY &&
	     r->depth != ASE_RGBA))
		return ase_fail(r, IMPORT_BROKEN);
	if (r->w > TTOA_SIZE_MAX || r->h > TTOA_SIZE_MAX)
		return ase_fail(r, IMPORT_SIZE);
	r->bpp = r->depth / 8;
	r->cols = (r->w + 7) / 8;
	r->ncells = r->cols * ((r->h + 7) / 8);
	return 0;
}

int ase_import(const void *data, size_t len, const char *layer,
               const char *anim, struct doc **out, int *why) {
	struct ase *r = calloc(1, sizeof(*r));
	int rc;

	*out = NULL;
	*why = IMPORT_OK;
	if (!r)
		return -1;
	r->p = data;
	r->len = len;
	if ((rc = ase_header(r)) < 0)
		goto out;
	r->ms = calloc((size_t)r->nframes, sizeof(*r->ms));
	r->used = malloc(2 * sizeof(*r->used));
	r->canvas = calloc((size_t)r->w * (size_t)r->h, 1);
	if (!r->ms || !r->used || !r->canvas) {
		rc = -1;
		goto out;
	}
	import_pal_init(r->used);
	if ((rc = ase_walk(r)) < 0)
		goto out;
	import_pal_order(r->used + 1, r->seed, r->nseed, r->used, r->remap);
	r->pass = 1;
	if (r->nout && !(r->cel = calloc((size_t)r->nframes * (size_t)r->nout,
	                                 sizeof(*r->cel)))) {
		rc = -1;
		goto out;
	}
	if ((rc = ase_walk(r)) < 0)
		goto out;
	rc = ase_build(r, layer, anim, out);
out:
	if (rc == -2)
		*why = r->why ? r->why : IMPORT_BROKEN;
	ase_free(r);
	free(r);
	return rc;
}
