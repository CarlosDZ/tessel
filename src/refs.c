#include "refs.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const struct ref *refs_get(const struct refs *c, const char *path) {
	for (int i = 0; i < REFS_CACHE; i++)
		if (c->r[i].path && !strcmp(c->r[i].path, path))
			return &c->r[i];
	return NULL;
}

static void refs_drop(struct ref *r) {
	image_free(&r->im);
	free(r->path);
	free(r->raw);
	memset(r, 0, sizeof(*r));
}

static struct ref *refs_slot(struct refs *c, const char *path,
                             const char *keep) {
	struct ref *old = NULL;

	for (int i = 0; i < REFS_CACHE; i++)
		if (c->r[i].path && !strcmp(c->r[i].path, path))
			return &c->r[i];
	for (int i = 0; i < REFS_CACHE; i++) {
		struct ref *r = &c->r[i];

		if (!r->path)
			return r;
		if (keep && !strcmp(r->path, keep))
			continue;
		if (!old || r->used < old->used)
			old = r;
	}
	return old;
}

static int refs_shrink(struct ref *r) {
	struct image *im = &r->im;
	int w = im->w, h = im->h;
	uint32_t *px;

	if (w <= REFS_SIDE && h <= REFS_SIDE)
		return 0;
	if (w >= h) {
		h = (int)(((long long)h * REFS_SIDE + w / 2) / w);
		w = REFS_SIDE;
	} else {
		w = (int)(((long long)w * REFS_SIDE + h / 2) / h);
		h = REFS_SIDE;
	}
	w = w < 1 ? 1 : w;
	h = h < 1 ? 1 : h;
	if (!(px = malloc((size_t)w * (size_t)h * sizeof(*px))))
		return -1;
	refs_trace(im, w, h, px);
	free(im->mem);
	im->mem = im->argb = px;
	im->w = w;
	im->h = h;
	free(r->raw);
	r->raw = NULL;
	r->nraw = 0;
	return 0;
}

int refs_put(struct refs *c, const char *path, const void *raw, size_t len,
             const char *keep, char *err) {
	struct ref *r = refs_slot(c, path, keep), n = {0};
	int rc = -2;

	err[0] = 0;
	if (!(n.path = strdup(path)))
		return -1;
	if (raw && (n.raw = malloc(len ? len : 1)) == NULL) {
		free(n.path);
		return -1;
	}
	if (raw) {
		memcpy(n.raw, raw, len);
		n.nraw = len;
		rc = decode_image(raw, len, &n.im, err);
		if (rc == 0 && (image_argb(&n.im) < 0 || refs_shrink(&n) < 0))
			rc = -1;
	}
	if (rc == -1) {
		image_free(&n.im);
		free(n.raw);
		free(n.path);
		return -1;
	}
	if (rc < 0) {
		image_free(&n.im);
		free(n.raw);
		n.raw = NULL;
		n.nraw = 0;
		n.bad = 1;
	}
	n.serial = ++c->serial;
	n.used = ++c->clock;
	refs_drop(r);
	*r = n;
	return rc;
}

void refs_clear(struct refs *c) {
	for (int i = 0; i < REFS_CACHE; i++)
		refs_drop(&c->r[i]);
}

int refs_fit(int iw, int ih, int bw, int bh) {
	long zx, zy, z;

	if (iw < 1 || ih < 1 || bw < 1 || bh < 1)
		return REFS_UNIT;
	zx = (long)bw * REFS_UNIT / iw;
	zy = (long)bh * REFS_UNIT / ih;
	z = zx < zy ? zx : zy;
	if (z >= REFS_UNIT)
		z = z / REFS_UNIT * REFS_UNIT;
	z = z < 1 ? 1 : z > REFS_ZOOM_MAX ? REFS_ZOOM_MAX : z;
	return (int)z;
}

int refs_zoom_step(int z, int up) {
	if (up)
		return z < REFS_UNIT           ? (2 * z > REFS_UNIT ? REFS_UNIT : 2 * z)
		       : 2 * z > REFS_ZOOM_MAX ? REFS_ZOOM_MAX
		                               : 2 * z;
	if (z > REFS_UNIT)
		return z / REFS_UNIT / 2 * REFS_UNIT < REFS_UNIT
		           ? REFS_UNIT
		           : z / REFS_UNIT / 2 * REFS_UNIT;
	return z / 2 < 1 ? 1 : z / 2;
}

static uint32_t refs_mean(const struct image *im, int x0, int y0, int x1,
                          int y1) {
	uint64_t a = 0, r = 0, g = 0, b = 0, n = 0;

	for (int y = y0; y < y1; y++)
		for (int x = x0; x < x1; x++) {
			uint32_t c = im->argb[(size_t)y * (size_t)im->w + (size_t)x];
			uint32_t ca = c >> 24;

			a += ca;
			r += (c >> 16 & 0xff) * ca;
			g += (c >> 8 & 0xff) * ca;
			b += (c & 0xff) * ca;
			n++;
		}
	if (!a)
		return 0;
	return (uint32_t)((a + n / 2) / n) << 24 |
	       (uint32_t)((r + a / 2) / a) << 16 |
	       (uint32_t)((g + a / 2) / a) << 8 | (uint32_t)((b + a / 2) / a);
}

int refs_trace(const struct image *im, int w, int h, uint32_t *out) {
	int fw, fh, fx, fy;

	if (!im->argb || im->w < 1 || im->h < 1 || w < 1 || h < 1)
		return -2;
	if ((long long)im->w * h <= (long long)im->h * w) {
		fh = h;
		fw = (int)(((long long)im->w * h + im->h / 2) / im->h);
	} else {
		fw = w;
		fh = (int)(((long long)im->h * w + im->w / 2) / im->w);
	}
	fw = fw < 1 ? 1 : fw;
	fh = fh < 1 ? 1 : fh;
	fx = (w - fw) / 2;
	fy = (h - fh) / 2;
	memset(out, 0, (size_t)w * (size_t)h * sizeof(*out));
	for (int y = 0; y < fh; y++) {
		int y0 = (int)((long long)y * im->h / fh);
		int y1 = (int)((long long)(y + 1) * im->h / fh);

		y1 = y1 > y0 ? y1 : y0 + 1;
		for (int x = 0; x < fw; x++) {
			int x0 = (int)((long long)x * im->w / fw);
			int x1 = (int)((long long)(x + 1) * im->w / fw);

			x1 = x1 > x0 ? x1 : x0 + 1;
			out[(size_t)(fy + y) * (size_t)w + (size_t)(fx + x)] =
			    refs_mean(im, x0, y0, x1, y1);
		}
	}
	return 0;
}

int refs_nearest(const uint32_t *argb, int n, uint32_t c) {
	long best = -1;
	int at = -1;

	for (int i = 1; i < n; i++) {
		long r1 = c >> 16 & 0xff, g1 = c >> 8 & 0xff, b1 = c & 0xff,
		     a1 = c >> 24;
		long r2 = argb[i] >> 16 & 0xff, g2 = argb[i] >> 8 & 0xff,
		     b2 = argb[i] & 0xff, a2 = argb[i] >> 24;
		long rm = (r1 + r2) / 2, dr = r1 - r2, dg = g1 - g2, db = b1 - b2,
		     da = a1 - a2;
		long dist = ((512 + rm) * dr * dr >> 8) + 4 * dg * dg +
		            ((767 - rm) * db * db >> 8) + 2 * da * da;

		if (best < 0 || dist < best) {
			best = dist;
			at = i;
		}
	}
	return at;
}
