#include "import.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
