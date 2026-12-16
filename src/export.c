#include "export.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "gif.h"
#include "png.h"
#include "project.h"

struct xp {
	const struct doc *d;
	const struct export_opts *o;
	int *cells;
	int n, cols, rows, k, fw, fh, gif, loop;
	uint32_t colors[256];
	int ncolors, many;
	uint8_t *px;
	uint32_t pal[TTOAP_PALETTE_MAX];
	uint8_t map[TTOAP_PALETTE_MAX];
};

static int xp_sheet(const struct xp *x) {
	return x->o->kind == EXPORT_SHEET || x->o->kind == EXPORT_PNG;
}

static int xp_cells(struct xp *x) {
	const struct doc *d = x->d;
	const struct export_opts *o = x->o;
	int first = o->frame, n = 1, all = o->kind == EXPORT_SHEET && o->all;

	if (o->kind != EXPORT_PNG && o->anim >= 0) {
		first = d->anims[o->anim].first;
		n = d->anims[o->anim].n;
		x->loop = d->anims[o->anim].loop;
	}
	x->cols = x->rows = 1;
	if (all) {
		for (int a = 0; a < d->nanims; a++)
			if (d->anims[a].n > x->cols)
				x->cols = d->anims[a].n;
		x->rows = 1 + d->nanims;
	} else if (o->kind == EXPORT_SHEET) {
		x->cols = o->cols < 1 || o->cols > n ? n : o->cols;
		x->rows = (n + x->cols - 1) / x->cols;
	}
	x->n = xp_sheet(x) ? x->cols * x->rows : n;
	if (!(x->cells = malloc((size_t)x->n * sizeof(*x->cells))))
		return -1;
	for (int i = 0; i < x->n; i++)
		x->cells[i] = -1;
	if (!all) {
		for (int i = 0; i < n; i++)
			x->cells[i] = first + i;
		return 0;
	}
	x->cells[0] = 0;
	for (int a = 0; a < d->nanims; a++)
		for (int j = 0; j < d->anims[a].n; j++)
			x->cells[(a + 1) * x->cols + j] = d->anims[a].first + j;
	return 0;
}

static int xp_size(const struct xp *x) {
	uint64_t w = (uint64_t)x->fw * (uint64_t)(xp_sheet(x) ? x->cols : 1);
	uint64_t h = (uint64_t)x->fh * (uint64_t)(xp_sheet(x) ? x->rows : 1);

	return w > EXPORT_SIDE_MAX || h > EXPORT_SIDE_MAX ||
	               w * h > EXPORT_PIXELS_MAX
	           ? -2
	           : 0;
}

static uint32_t xp_norm(const struct xp *x, int i, uint32_t c) {
	if (i == 0 || c >> 24 == 0)
		return 0;
	if (!x->gif)
		return c;
	return c >> 24 < EXPORT_ALPHA_CUT ? 0 : 0xff000000u | (c & 0xffffff);
}

static int xp_find(const struct xp *x, uint32_t c) {
	for (int i = 0; i < x->ncolors; i++)
		if (x->colors[i] == c)
			return i;
	return -1;
}

static void xp_add(struct xp *x, uint32_t c) {
	if (xp_find(x, c) >= 0)
		return;
	if (x->ncolors == 256)
		x->many = 1;
	else
		x->colors[x->ncolors++] = c;
}

static void xp_frame(struct xp *x, int f) {
	const struct doc *d = x->d;

	doc_render(d, f, (struct rect){0, 0, d->w, d->h}, x->px, (size_t)d->w);
	theme_palette(x->o->theme, d, f, x->pal);
	for (int i = 0; i < d->npal; i++)
		x->pal[i] = xp_norm(x, i, x->pal[i]);
	if (x->many)
		return;
	for (int i = 0; i < d->npal; i++) {
		int at = xp_find(x, x->pal[i]);

		x->map[i] = (uint8_t)(at < 0 ? 0 : at);
	}
}

static void xp_colors(struct xp *x) {
	size_t npx = (size_t)x->d->w * (size_t)x->d->h;
	uint8_t used[TTOAP_PALETTE_MAX];

	for (int c = 0; c < x->n && !x->many; c++) {
		if (x->cells[c] < 0) {
			xp_add(x, 0);
			continue;
		}
		xp_frame(x, x->cells[c]);
		memset(used, 0, sizeof(used));
		for (size_t i = 0; i < npx; i++)
			used[x->px[i]] = 1;
		for (int i = 0; i < x->d->npal; i++)
			if (used[i])
				xp_add(x, x->pal[i]);
	}
}

static void xp_blit(const struct xp *x, void *dst, size_t stride, int fill,
                    int wide) {
	for (int y = 0; y < x->fh; y++) {
		const uint8_t *s = x->px + (size_t)(y / x->k) * (size_t)x->d->w;

		for (int i = 0; i < x->fw; i++) {
			size_t at = (size_t)y * stride + (size_t)i;

			if (wide)
				((uint32_t *)dst)[at] = fill < 0 ? x->pal[s[i / x->k]] : 0;
			else
				((uint8_t *)dst)[at] =
				    fill < 0 ? x->map[s[i / x->k]] : (uint8_t)fill;
		}
	}
}

static int xp_still(struct xp *x, void **out, size_t *len) {
	size_t w = (size_t)x->fw * (size_t)x->cols,
	       h = (size_t)x->fh * (size_t)x->rows;
	void *buf = calloc(w * h, x->many ? 4 : 1);
	int zero = xp_find(x, 0), rc;
	struct png p;

	if (!buf)
		return -1;
	for (int c = 0; c < x->n; c++) {
		size_t at = (size_t)(c / x->cols) * (size_t)x->fh * w +
		            (size_t)(c % x->cols) * (size_t)x->fw;
		void *cell = x->many ? (void *)((uint32_t *)buf + at)
		                     : (void *)((uint8_t *)buf + at);

		if (x->cells[c] >= 0)
			xp_frame(x, x->cells[c]);
		xp_blit(x, cell, w, x->cells[c] < 0 ? (zero < 0 ? 0 : zero) : -1,
		        x->many);
	}
	rc = png_begin(&p, (int)w, (int)h, x->many ? NULL : x->colors,
	               x->many ? 0 : x->ncolors, 0, 0);
	if (rc == 0)
		rc = png_frame(&p, x->many ? NULL : buf, x->many ? buf : NULL, 0);
	if (rc == 0)
		rc = png_end(&p, out, len);
	png_free(&p);
	free(buf);
	return rc;
}

static int xp_anim(struct xp *x, void **out, size_t *len) {
	int wide = x->many && !x->gif, t = xp_find(x, 0), rc;
	void *buf = malloc((size_t)x->fw * (size_t)x->fh * (wide ? 4 : 1));
	struct png p;
	struct gif g;

	if (!buf)
		return -1;
	if (x->gif)
		rc = gif_begin(&g, x->fw, x->fh, x->many ? NULL : x->colors,
		               x->many ? 0 : x->ncolors, x->loop);
	else
		rc = png_begin(&p, x->fw, x->fh, x->many ? NULL : x->colors,
		               x->many ? 0 : x->ncolors, x->n, x->loop ? 0 : 1);
	for (int c = 0; c < x->n && rc == 0; c++) {
		int f = x->cells[c], ms = x->d->frames[f].duration;

		xp_frame(x, f);
		if (x->gif && x->many)
			for (int i = 0; i < x->d->npal; i++)
				x->map[i] = (uint8_t)(x->pal[i] ? i : 0);
		xp_blit(x, buf, (size_t)x->fw, -1, wide);
		if (x->gif && x->many)
			rc = gif_frame(&g, buf, x->pal, x->d->npal, 0, ms);
		else if (x->gif)
			rc = gif_frame(&g, buf, NULL, 0, t, ms);
		else
			rc = png_frame(&p, wide ? NULL : buf, wide ? buf : NULL, ms);
	}
	if (rc == 0)
		rc = x->gif ? gif_end(&g, out, len) : png_end(&p, out, len);
	if (x->gif)
		gif_free(&g);
	else
		png_free(&p);
	free(buf);
	return rc;
}

int export_build(const struct doc *d, const struct export_opts *o, void **out,
                 size_t *len, char *err) {
	struct xp x;
	int rc;

	*out = NULL;
	*len = 0;
	err[0] = 0;
	if (o->kind == EXPORT_TOA)
		return project_build(d, out, len, err);
	if (o->kind < 0 || o->kind >= EXPORT_KINDS || o->scale < 1 ||
	    o->scale > EXPORT_SCALE_MAX || o->frame < 0 || o->frame >= d->nframes ||
	    o->anim >= d->nanims)
		return -2;
	memset(&x, 0, sizeof(x));
	x.d = d;
	x.o = o;
	x.k = o->scale;
	x.fw = d->w * o->scale;
	x.fh = d->h * o->scale;
	x.gif = o->kind == EXPORT_GIF;
	if ((rc = xp_cells(&x)) == 0 && (rc = xp_size(&x)) == 0) {
		if (!(x.px = malloc((size_t)d->w * (size_t)d->h))) {
			rc = -1;
		} else {
			xp_colors(&x);
			rc = xp_sheet(&x) ? xp_still(&x, out, len) : xp_anim(&x, out, len);
		}
	}
	free(x.cells);
	free(x.px);
	return rc;
}

const char *export_ext(int kind) {
	switch (kind) {
	case EXPORT_GIF:
		return "gif";
	case EXPORT_TOA:
		return "toa";
	default:
		return "png";
	}
}
