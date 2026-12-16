#include "import.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "project.h"
#include "tile.h"

static void import_color(struct doc_color *dc, uint32_t c) {
	memset(dc, 0, sizeof(*dc));
	dc->c.kind = TTOA_FIXED;
	dc->c.alpha = (uint8_t)(c >> 24);
	dc->c.r = (uint8_t)(c >> 16);
	dc->c.g = (uint8_t)(c >> 8);
	dc->c.b = (uint8_t)c;
}

void import_pal_init(struct import_pal *m) {
	memset(m, 0, sizeof(*m));
	m->n = 1;
}

static uint32_t import_slot(const struct import_pal *m, uint32_t c) {
	uint32_t at = (c * 2654435761u) >> 22;

	while (m->key[at] && m->key[at] != c)
		at = (at + 1) & (IMPORT_SLOTS - 1);
	return at;
}

int import_pal_get(const struct import_pal *m, uint32_t c) {
	uint32_t at;

	if (c >> 24 == 0)
		return 0;
	at = import_slot(m, c);
	return m->key[at] ? m->val[at] : -1;
}

int import_pal_add(struct import_pal *m, uint32_t c) {
	uint32_t at;

	if (c >> 24 == 0)
		return 0;
	at = import_slot(m, c);
	if (m->key[at])
		return m->val[at];
	if (m->n == TTOAP_PALETTE_MAX)
		return -1;
	m->key[at] = c;
	m->val[at] = (uint8_t)m->n;
	m->argb[m->n] = c;
	return m->n++;
}

void import_pal_order(struct import_pal *out, const uint32_t *seed, int nseed,
                      const struct import_pal *used, uint8_t *remap) {
	int i, k;

	import_pal_init(out);
	remap[0] = 0;
	for (i = 0; i < nseed && import_pal_add(out, seed[i]) >= 0; i++)
		;
	for (k = 1; i == nseed && k < used->n; k++) {
		int v = import_pal_add(out, used->argb[k]);

		if (v < 0)
			break;
		remap[k] = (uint8_t)v;
	}
	if (i == nseed && k == used->n)
		return;
	import_pal_init(out);
	for (i = 0; i < nseed; i++)
		if (import_pal_get(used, seed[i]) > 0)
			import_pal_add(out, seed[i]);
	for (k = 1; k < used->n; k++)
		remap[k] = (uint8_t)import_pal_add(out, used->argb[k]);
}

void import_pal_doc(const struct import_pal *m, struct doc *d) {
	d->npal = m->n;
	memset(&d->pal[0], 0, sizeof(d->pal[0]));
	d->pal[0].c.kind = TTOA_FIXED;
	for (int i = 1; i < m->n; i++)
		import_color(&d->pal[i], m->argb[i]);
}

static uint32_t import_px(const struct image *im, size_t i) {
	return im->idx ? im->pal[im->idx[i]] : im->argb[i];
}

static int import_map(const struct image *im, uint8_t *px,
                      struct import_pal *used, struct import_pal *out) {
	size_t npx = (size_t)im->w * (size_t)im->h;
	uint8_t remap[TTOAP_PALETTE_MAX];

	import_pal_init(used);
	for (size_t i = 0; i < npx; i++) {
		int v = import_pal_add(used, import_px(im, i));

		if (v < 0)
			return 1;
		px[i] = (uint8_t)v;
	}
	import_pal_order(out, im->pal, im->idx ? im->npal : 0, used, remap);
	for (size_t i = 0; i < npx; i++)
		px[i] = remap[px[i]];
	return 0;
}

int import_cel(struct doc *d, int f, int l, const uint8_t *px, size_t stride,
               struct rect r) {
	struct tile ***slot = &d->cel[(size_t)f * (size_t)d->nlayers + (size_t)l];
	uint8_t t[TILE_PX];

	if (r.w < 1 || r.h < 1)
		return 0;
	for (int row = r.y / 8; row <= (r.y + r.h - 1) / 8; row++)
		for (int col = r.x / 8; col <= (r.x + r.w - 1) / 8; col++) {
			int cell = row * d->cols + col, cx = col * 8, cy = row * 8;

			for (int y = 0; y < 8; y++)
				for (int x = 0; x < 8; x++)
					t[y * 8 + x] =
					    cx + x < d->w && cy + y < d->h
					        ? px[(size_t)(cy + y) * stride + (size_t)(cx + x)]
					        : 0;
			if (tile_blank(t))
				continue;
			if (!*slot && !(*slot = calloc((size_t)d->ncells, sizeof(**slot))))
				return -1;
			if ((*slot)[cell])
				tile_unref((*slot)[cell]);
			if (!((*slot)[cell] = tile_new(t)))
				return -1;
		}
	return 0;
}

static const uint8_t *import_cell(const struct image *im, const uint8_t *px,
                                  int cw, int ch, int c) {
	int cols = im->w / cw;

	return px + (size_t)(c / cols) * (size_t)ch * (size_t)im->w +
	       (size_t)(c % cols) * (size_t)cw;
}

static int import_blank(const struct image *im, const uint8_t *px, int cw,
                        int ch, int c) {
	const uint8_t *p = import_cell(im, px, cw, ch, c);

	for (int y = 0; y < ch; y++)
		for (int x = 0; x < cw; x++)
			if (p[(size_t)y * (size_t)im->w + (size_t)x])
				return 0;
	return 1;
}

int import_image(const struct image *im, int cw, int ch, const char *layer,
                 const char *anim, struct doc **out, int *why) {
	struct import_pal *m = malloc(2 * sizeof(*m));
	uint8_t *px = malloc((size_t)im->w * (size_t)im->h);
	struct doc *d = NULL;
	int n, rc;

	*out = NULL;
	*why = IMPORT_OK;
	if (!m || !px) {
		rc = -1;
		goto out;
	}
	if (cw < 1 || ch < 1 || cw > im->w || ch > im->h || cw > TTOA_SIZE_MAX ||
	    ch > TTOA_SIZE_MAX || !doc_label_ok(layer) || !doc_name_ok(anim)) {
		*why = IMPORT_SIZE;
		rc = -2;
		goto out;
	}
	if (import_map(im, px, m + 1, m)) {
		*why = IMPORT_COLORS;
		rc = -2;
		goto out;
	}
	n = (im->w / cw) * (im->h / ch);
	while (n > 1 && import_blank(im, px, cw, ch, n - 1))
		n--;
	if (n > TTOA_FRAMES_MAX - 1)
		n = TTOA_FRAMES_MAX - 1;
	if ((rc = doc_alloc(&d, cw, ch, 1, n > 1 ? n + 1 : 1)) < 0)
		goto out;
	import_pal_doc(m, d);
	snprintf(d->layers[0].name, sizeof(d->layers[0].name), "%s", layer);
	if (n > 1) {
		if ((rc = doc_reserve_anims(d)) < 0)
			goto out;
		d->nanims = 1;
		snprintf(d->anims[0].name, sizeof(d->anims[0].name), "%s", anim);
		d->anims[0].loop = 1;
		d->anims[0].first = 1;
		d->anims[0].n = n;
		for (int f = 1; f <= n; f++)
			d->frames[f].duration = DOC_FRAME_MS;
	}
	for (int f = 0; f < d->nframes && rc == 0; f++)
		rc = import_cel(d, f, 0, import_cell(im, px, cw, ch, f ? f - 1 : 0),
		                (size_t)im->w, (struct rect){0, 0, cw, ch});
	if (rc == 0) {
		doc_touch_all(d);
		rc = doc_flush(d);
	}
out:
	if (rc < 0)
		doc_free(d);
	else
		*out = d;
	free(px);
	free(m);
	return rc;
}

void import_name(const char *path, char *out, size_t n) {
	const char *base = path, *end;

	for (const char *p = path; *p; p++)
		if (*p == '/' || *p == '\\')
			base = p + 1;
	if (!(end = strrchr(base, '.')) || end == base)
		end = base + strlen(base);
	import_clean(base, (size_t)(end - base), out, n);
}

void import_clean(const char *s, size_t len, char *out, size_t n) {
	size_t k = 0;
	int gap = 0;

	for (const char *p = s; p < s + len && k + 1 < n && k < TTOA_NAME_MAX;
	     p++) {
		int ok = (*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') ||
		         (*p >= '0' && *p <= '9') || *p == '_' || *p == '.' ||
		         *p == '-';

		if (!ok) {
			gap = k > 0;
			continue;
		}
		if (gap && k + 2 < n && k + 1 < TTOA_NAME_MAX)
			out[k++] = '_';
		gap = 0;
		out[k++] = *p;
	}
	out[k] = 0;
	if (!k)
		snprintf(out, n, "%s", "anim");
}

int import_is_toa(const void *data, size_t len) {
	const char *p = data;

	return len > 3 && p[0] == 'T' && p[1] == 'O' && p[2] == 'A' && p[3] != 'P';
}

static void import_cells(const uint16_t *map, size_t n, uint32_t *out) {
	for (size_t i = 0; i < n; i++)
		out[i] = (map[i] & TTOA_CELL_TILE) |
		         (map[i] & TTOA_CELL_HFLIP ? TTOAP_CELL_HFLIP : 0) |
		         (map[i] & TTOA_CELL_VFLIP ? TTOAP_CELL_VFLIP : 0);
}

static int import_chg(struct ttoa_palchg **chg, uint32_t *n, uint32_t *cap,
                      int e, const struct ttoa_color *c) {
	if (*n == IMPORT_PALCHG_MAX)
		return -2;
	if (*n == *cap) {
		uint32_t nc = *cap ? *cap * 2 : 256;
		struct ttoa_palchg *p = realloc(*chg, nc * sizeof(*p));

		if (!p)
			return -1;
		*chg = p;
		*cap = nc;
	}
	(*chg)[(*n)++] = (struct ttoa_palchg){(uint16_t)e, 0, *c};
	return 0;
}

static int import_toap(const struct ttoa *t, const char *layer, int nframes,
                       struct doc **out, int *why, char *err) {
	size_t cells = (size_t)t->cols * (size_t)t->rows, size;
	struct ttoa_color pal[TTOAP_PALETTE_MAX];
	struct ttoap_layer lay = {0, 0};
	uint32_t *maps = calloc((size_t)nframes * cells, sizeof(*maps));
	uint32_t *cels = calloc((size_t)nframes, sizeof(*cels)), npal = 0, cap = 0;
	struct ttoap_frame *frames = calloc((size_t)nframes, sizeof(*frames));
	struct ttoa_anim *anims = calloc((size_t)t->nanims + 1, sizeof(*anims));
	uint8_t *tiles = calloc((size_t)t->ntiles * TILE_PX + 1, 1);
	uint16_t *map = malloc(cells * sizeof(*map));
	struct ttoa_palchg *chg = NULL;
	int entries = 1 << t->bpp, k = 1, rc = -1;
	void *buf = NULL;

	if (!maps || !cels || !frames || !anims || !tiles || !map)
		goto out;
	for (int i = 0; i < t->ntiles; i++)
		for (int p = 0; p < TILE_PX; p++)
			tiles[(size_t)i * TILE_PX + (size_t)p] =
			    (uint8_t)ttoa_pixel(ttoa_tile(t, i + 1), t->bpp, p % 8, p / 8);
	import_cells(t->map, cells, maps);
	cels[0] = 1;
	for (int a = 0; a < t->nanims; a++) {
		const struct ttoa_anim *an = &t->anims[a];

		anims[a] =
		    (struct ttoa_anim){an->name, an->flags, (uint16_t)k, an->nframes};
		memcpy(map, t->map, cells * sizeof(*map));
		memcpy(pal, t->palette, (size_t)entries * sizeof(*pal));
		for (int j = 0; j < an->nframes; j++, k++) {
			uint32_t first = npal;

			ttoa_step(t, an->first + j, map, pal);
			for (int e = 1; e < entries; e++)
				if (memcmp(&pal[e], &t->palette[e], sizeof(pal[e])) &&
				    (rc = import_chg(&chg, &npal, &cap, e, &pal[e])) < 0)
					goto out;
			frames[k] = (struct ttoap_frame){t->frames[an->first + j].duration,
			                                 (uint16_t)(npal - first), first};
			import_cells(map, cells, maps + (size_t)k * cells);
			cels[k] = (uint32_t)k + 1;
		}
	}
	{
		struct ttoap p = {
		    .width = t->width,
		    .height = t->height,
		    .npal = entries,
		    .nlayers = 1,
		    .nanims = t->nanims,
		    .nframes = nframes,
		    .npalchg = npal,
		    .nmaps = (uint32_t)nframes,
		    .ntiles = (uint32_t)t->ntiles,
		    .names_len = t->names_len,
		    .text_len = strlen(layer) + 1,
		    .palette = t->palette,
		    .layers = &lay,
		    .anims = anims,
		    .frames = frames,
		    .palchg = chg,
		    .cels = cels,
		    .maps = maps,
		    .tiles = tiles,
		    .names = t->names,
		    .text = layer,
		};

		rc = -2;
		if (!(size = ttoap_size(&p)))
			goto out;
		rc = -1;
		if (!(buf = malloc(size)))
			goto out;
		if (ttoap_write(&p, buf, size) < 0) {
			snprintf(err, DOC_ERR, "%s", p.err);
			*why = IMPORT_BROKEN;
			rc = -2;
			goto out;
		}
	}
	rc = project_load(buf, size, out, err);
	if (rc == -2)
		*why = IMPORT_BROKEN;
out:
	if (rc == -2 && *why == IMPORT_OK)
		*why = IMPORT_SIZE;
	free(buf);
	free(chg);
	free(map);
	free(tiles);
	free(anims);
	free(frames);
	free(cels);
	free(maps);
	return rc;
}

int import_toa(const void *data, size_t len, const char *layer,
               struct doc **out, int *why, char *err) {
	struct ttoa t;
	int nframes = 1;

	*out = NULL;
	*why = IMPORT_OK;
	err[0] = 0;
	if (ttoa_open(data, len, &t) < 0) {
		snprintf(err, DOC_ERR, "%s", t.err);
		*why = IMPORT_BROKEN;
		return -2;
	}
	for (int a = 0; a < t.nanims; a++)
		nframes += t.anims[a].nframes;
	if (nframes > TTOA_FRAMES_MAX ||
	    (uint64_t)nframes * (uint64_t)t.cols * (uint64_t)t.rows >
	        IMPORT_CELLS_MAX) {
		*why = IMPORT_SIZE;
		return -2;
	}
	return import_toap(&t, layer, nframes, out, why, err);
}
