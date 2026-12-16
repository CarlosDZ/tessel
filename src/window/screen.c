#include <stdlib.h>
#include <string.h>

#include "screen.h"

static const char *const screen_tones[] = {
    "",       "background", "surface", "text",  "dim",
    "border", "focus",      "accent",  "alert",
};

static const uint32_t screen_fallback[] = {
    0,           0xff0f1417u, 0xff1f2529u, 0xffccd2d6u, 0xff889196u,
    0xff3e494fu, 0xff5c96ffu, 0xff66dc5cu, 0xffff1712u,
};

void screen_init(struct screen *s, SDL_Renderer *ren) {
	memset(s, 0, sizeof(*s));
	s->ren = ren;
	comp_init(&s->comp);
	view_init(&s->canvas);
	view_init(&s->preview);
	s->stale = 1;
}

static void screen_drop(SDL_Texture **t) {
	if (*t)
		SDL_DestroyTexture(*t);
	*t = NULL;
}

void screen_free(struct screen *s) {
	screen_drop(&s->under);
	screen_drop(&s->over);
	for (int i = 0; i < COMP_IMAGES; i++)
		screen_drop(&s->img[i].t);
	comp_free(&s->comp);
	view_free(&s->canvas);
	view_free(&s->preview);
	free(s->argb);
	memset(s, 0, sizeof(*s));
}

void screen_stale(struct screen *s) { s->stale = 1; }

static SDL_Texture *screen_texture(struct screen *s, int w, int h,
                                   SDL_BlendMode blend) {
	SDL_Texture *t = SDL_CreateTexture(s->ren, SDL_PIXELFORMAT_ARGB8888,
	                                   SDL_TEXTUREACCESS_STATIC, w, h);

	if (!t)
		return NULL;
	if (!SDL_SetTextureBlendMode(t, blend) ||
	    !SDL_SetTextureScaleMode(t, SDL_SCALEMODE_NEAREST)) {
		SDL_DestroyTexture(t);
		return NULL;
	}
	return t;
}

static uint32_t *screen_scratch(struct screen *s, size_t n) {
	if (n > s->cap) {
		uint32_t *p = realloc(s->argb, n * sizeof(*p));

		if (!p)
			return NULL;
		s->argb = p;
		s->cap = n;
	}
	return s->argb;
}

static int screen_size(struct screen *s, int w, int h) {
	if (s->under && s->over && w == s->w && h == s->h)
		return 0;
	screen_drop(&s->under);
	screen_drop(&s->over);
	s->w = s->h = 0;
	s->under = screen_texture(s, w, h, SDL_BLENDMODE_NONE);
	s->over = screen_texture(s, w, h, SDL_BLENDMODE_BLEND_PREMULTIPLIED);
	if (!s->under || !s->over)
		return -1;
	s->w = w;
	s->h = h;
	s->stale = 1;
	return 0;
}

static int screen_image(struct screen *s, struct screen_image *im, int w,
                        int h) {
	if (im->t && im->w == w && im->h == h)
		return 0;
	screen_drop(&im->t);
	im->w = im->h = 0;
	if (!(im->t = screen_texture(s, w, h, SDL_BLENDMODE_BLEND_PREMULTIPLIED)))
		return -1;
	im->w = w;
	im->h = h;
	return 1;
}

static int screen_zone(struct screen *s, struct screen_image *im,
                       const struct view *v, struct rect z) {
	uint32_t *p = screen_scratch(s, (size_t)z.w * (size_t)z.h);
	SDL_Rect r = {z.x, z.y, z.w, z.h};

	if (!p)
		return -1;
	for (int y = 0; y < z.h; y++) {
		const uint8_t *src =
		    v->px + (size_t)(z.y + y) * (size_t)v->w + (size_t)z.x;

		for (int x = 0; x < z.w; x++)
			p[(size_t)y * (size_t)z.w + (size_t)x] = im->lut[src[x]];
	}
	s->stale = 1;
	return SDL_UpdateTexture(im->t, &r, p, z.w * 4) ? 0 : -1;
}

static int screen_view(struct screen *s, int id, struct view *v,
                       const struct app *a, int f) {
	struct screen_image *im = &s->img[id];
	uint32_t lut[TTOAP_PALETTE_MAX];
	int full;

	if (!a->doc || f < 0 || f >= a->doc->nframes)
		return 0;
	if (view_update(v, a->doc, f, a->other) < 0)
		return -1;
	for (int i = 0; i < TTOAP_PALETTE_MAX; i++)
		lut[i] = comp_premul(theme_resolve(a->theme, &v->pal[i]));
	full = v->fresh || memcmp(lut, im->lut, sizeof(lut));
	v->fresh = 0;
	switch (screen_image(s, im, v->w, v->h)) {
	case -1:
		view_reset(v);
		return -1;
	case 1:
		full = 1;
		break;
	}
	memcpy(im->lut, lut, sizeof(lut));
	if (full)
		return screen_zone(s, im, v, (struct rect){0, 0, v->w, v->h});
	for (int i = 0; i < v->nzone; i++)
		if (screen_zone(s, im, v, v->zone[i]) < 0)
			return -1;
	return 0;
}

static int screen_checker(struct screen *s, const struct scene *sc) {
	struct screen_image *im = &s->img[SCENE_CHECKER];
	int w = sc->checker_w < 2048 ? sc->checker_w : 2048;
	int h = sc->checker_h < 2048 ? sc->checker_h : 2048;
	uint32_t c[2] = {comp_premul(sc->checker[0]), comp_premul(sc->checker[1])};
	uint32_t *p;
	SDL_Rect r = {0, 0, w, h};
	int made;

	if (w < 1 || h < 1)
		return 0;
	if ((made = screen_image(s, im, w, h)) < 0)
		return -1;
	if (!made && im->key[0] == c[0] && im->key[1] == c[1])
		return 0;
	if (!(p = screen_scratch(s, (size_t)w * (size_t)h)))
		return -1;
	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x++)
			p[(size_t)y * (size_t)w + (size_t)x] = c[(x + y) & 1];
	im->key[0] = c[0];
	im->key[1] = c[1];
	s->stale = 1;
	return SDL_UpdateTexture(im->t, &r, p, w * 4) ? 0 : -1;
}

static int screen_pixels(struct screen *s, int id, const uint32_t *argb, int w,
                         int h, uint32_t serial, SDL_ScaleMode mode) {
	struct screen_image *im = &s->img[id];
	SDL_Rect r = {0, 0, w, h};
	uint32_t *p;
	int ok;

	if (!argb || w < 1 || h < 1 || (im->t && im->key[0] == serial))
		return 0;
	im->key[0] = serial;
	if (screen_image(s, im, w, h) < 0 || !SDL_SetTextureScaleMode(im->t, mode))
		goto skip;
	if (!(p = screen_scratch(s, (size_t)w * (size_t)h)))
		return -1;
	for (size_t i = 0; i < (size_t)w * (size_t)h; i++)
		p[i] = comp_premul(argb[i]);
	ok = SDL_UpdateTexture(im->t, &r, p, w * 4);
	s->stale = 1;
	if (ok)
		return 0;
skip:
	screen_drop(&im->t);
	im->w = im->h = 0;
	return 0;
}

static int screen_upload(struct screen *s) {
	for (int i = 0; i < s->comp.ndirty; i++) {
		struct rect d = s->comp.dirty[i];
		SDL_Rect r = {d.x, d.y, d.w, d.h};
		size_t off = (size_t)d.y * (size_t)s->w + (size_t)d.x;

		if (!SDL_UpdateTexture(s->under, &r, s->comp.under + off, s->w * 4) ||
		    !SDL_UpdateTexture(s->over, &r, s->comp.over + off, s->w * 4))
			return -1;
	}
	s->stale = 1;
	return 0;
}

static int screen_draw(struct screen *s) {
	int ok = SDL_SetRenderDrawColor(s->ren, 0, 0, 0, 255) &&
	         SDL_RenderClear(s->ren) &&
	         SDL_RenderTexture(s->ren, s->under, NULL, NULL);

	for (int i = 0; ok && i < s->comp.ndraw; i++) {
		const struct comp_draw *d = &s->comp.draw[i];
		SDL_Rect clip = {d->clip.x, d->clip.y, d->clip.w, d->clip.h};
		SDL_FRect dst = {(float)d->dest.x, (float)d->dest.y, (float)d->dest.w,
		                 (float)d->dest.h};

		ok = SDL_SetRenderClipRect(s->ren, &clip) &&
		     SDL_SetTextureAlphaMod(s->img[d->image].t,
		                            (Uint8)(255 - d->fade)) &&
		     SDL_RenderTexture(s->ren, s->img[d->image].t, NULL, &dst);
	}
	ok = SDL_SetRenderClipRect(s->ren, NULL) && ok &&
	     SDL_RenderTexture(s->ren, s->over, NULL, NULL);
	return ok ? 0 : -1;
}

static int screen_present(struct screen *s) {
	if (screen_draw(s) < 0 || !SDL_RenderPresent(s->ren))
		return -1;
	s->stale = 0;
	s->frames++;
	return 1;
}

int screen_frame(struct screen *s, const struct scene *sc,
                 const struct app *a) {
	int img[COMP_IMAGES][2];
	uint32_t tone[TONE_ARGB];
	int w, h, rc;

	if (!SDL_GetCurrentRenderOutputSize(s->ren, &w, &h))
		return -1;
	if (w < 1 || h < 1)
		return 0;
	if (screen_size(s, w, h) < 0 ||
	    screen_view(s, SCENE_CANVAS, &s->canvas, a, sc->canvas_frame) < 0 ||
	    screen_view(s, SCENE_PREVIEW, &s->preview, a, sc->preview_frame) < 0 ||
	    screen_checker(s, sc) < 0 ||
	    (sc->ref && !sc->ref->bad &&
	     screen_pixels(s, SCENE_REF, sc->ref->im.argb, sc->ref->im.w,
	                   sc->ref->im.h, sc->ref->serial,
	                   SDL_SCALEMODE_LINEAR) < 0) ||
	    screen_pixels(s, SCENE_TRACE, sc->trace, sc->trace_w, sc->trace_h,
	                  sc->trace_serial, SDL_SCALEMODE_NEAREST) < 0)
		return -1;
	for (int i = 0; i < COMP_IMAGES; i++) {
		img[i][0] = s->img[i].t ? s->img[i].w : 0;
		img[i][1] = s->img[i].t ? s->img[i].h : 0;
	}
	for (int i = 0; i < TONE_ARGB; i++)
		tone[i] = theme_get(a->theme, screen_tones[i], screen_fallback[i]);
	tone[TONE_NONE] = 0;
	if ((rc = comp_frame(&s->comp, sc, w, h, tone, img)) < 0)
		return -1;
	if (rc > 0 && screen_upload(s) < 0)
		return -1;
	return s->stale ? screen_present(s) : 0;
}
