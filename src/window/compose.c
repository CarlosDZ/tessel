#include <stdlib.h>
#include <string.h>

#include "compose.h"

static int comp_empty(struct rect r) { return r.w <= 0 || r.h <= 0; }

static struct rect comp_cut(struct rect a, struct rect b) {
	int x0 = a.x > b.x ? a.x : b.x, y0 = a.y > b.y ? a.y : b.y;
	int x1 = a.x + a.w < b.x + b.w ? a.x + a.w : b.x + b.w;
	int y1 = a.y + a.h < b.y + b.h ? a.y + a.h : b.y + b.h;

	if (x1 <= x0 || y1 <= y0)
		return (struct rect){0, 0, 0, 0};
	return (struct rect){x0, y0, x1 - x0, y1 - y0};
}

static struct rect comp_join(struct rect a, struct rect b) {
	int x0, y0, x1, y1;

	if (comp_empty(a))
		return b;
	if (comp_empty(b))
		return a;
	x0 = a.x < b.x ? a.x : b.x;
	y0 = a.y < b.y ? a.y : b.y;
	x1 = a.x + a.w > b.x + b.w ? a.x + a.w : b.x + b.w;
	y1 = a.y + a.h > b.y + b.h ? a.y + a.h : b.y + b.h;
	return (struct rect){x0, y0, x1 - x0, y1 - y0};
}

static int comp_meet(struct rect a, struct rect b) {
	return !comp_empty(comp_cut(a, b));
}

uint32_t comp_premul(uint32_t argb) {
	uint32_t a = argb >> 24;

	if (a == 255)
		return argb;
	return a << 24 | ((argb >> 16 & 0xff) * a + 127) / 255 << 16 |
	       ((argb >> 8 & 0xff) * a + 127) / 255 << 8 |
	       ((argb & 0xff) * a + 127) / 255;
}

void comp_init(struct comp *p) {
	memset(p, 0, sizeof(*p));
	p->fresh = 1;
}

static void comp_buffers_free(struct comp *p) {
	tdraw_canvas_free(p->cu);
	tdraw_canvas_free(p->co);
	free(p->under);
	free(p->over);
	p->cu = p->co = NULL;
	p->under = p->over = NULL;
	p->w = p->h = 0;
}

void comp_free(struct comp *p) {
	comp_buffers_free(p);
	free(p->cell);
	memset(p, 0, sizeof(*p));
}

void comp_fonts(struct comp *p, struct tdraw_font *font,
                struct tdraw_font *bold) {
	struct tdraw_font_metrics m = {0, 0, 0};

	if (font)
		tdraw_font_metrics(font, &m);
	p->font = font;
	p->bold = bold;
	p->font_h = m.height;
	p->fresh = 1;
}

static int comp_buffers(struct comp *p, int w, int h) {
	size_t n = (size_t)w * (size_t)h;

	comp_buffers_free(p);
	if (w < 1 || h < 1)
		return 0;
	p->under = calloc(n, sizeof(*p->under));
	p->over = calloc(n, sizeof(*p->over));
	if (p->under && p->over) {
		p->cu = tdraw_canvas_new(p->under, w, h, w * 4);
		p->co = tdraw_canvas_new(p->over, w, h, w * 4);
	}
	if (!p->cu || !p->co) {
		comp_buffers_free(p);
		return -1;
	}
	p->w = w;
	p->h = h;
	return 0;
}

static void comp_dirty(struct comp *p, struct rect r) {
	r = comp_cut(r, (struct rect){0, 0, p->w, p->h});
	if (comp_empty(r))
		return;
	for (int i = 0; i < p->ndirty; i++)
		if (comp_meet(p->dirty[i], r)) {
			p->dirty[i] = comp_join(p->dirty[i], r);
			return;
		}
	if (p->ndirty == COMP_DIRTY) {
		for (int i = 1; i < p->ndirty; i++)
			p->dirty[0] = comp_join(p->dirty[0], p->dirty[i]);
		p->dirty[0] = comp_join(p->dirty[0], r);
		p->ndirty = 1;
		return;
	}
	p->dirty[p->ndirty++] = r;
}

static int comp_color_same(struct sc_color a, struct sc_color b) {
	return a.tone == b.tone && (a.tone != TONE_ARGB || a.argb == b.argb);
}

static int comp_shape_same(const struct sc_shape *a, const struct sc_shape *b) {
	return a->kind == b->kind && a->r.x == b->r.x && a->r.y == b->r.y &&
	       a->r.w == b->r.w && a->r.h == b->r.h &&
	       comp_color_same(a->fill, b->fill) &&
	       comp_color_same(a->line, b->line) && a->line_px == b->line_px &&
	       a->image == b->image && a->scale == b->scale && a->ix == b->ix &&
	       a->iy == b->iy && a->fade == b->fade;
}

static struct rect comp_fit(const struct sc_shape *s, int iw, int ih) {
	struct rect r = s->r, d;
	int k;

	if (s->scale > 0)
		return (struct rect){s->ix, s->iy,
		                     (int)((long long)iw * s->scale / SCENE_UNIT),
		                     (int)((long long)ih * s->scale / SCENE_UNIT)};
	k = r.w / iw < r.h / ih ? r.w / iw : r.h / ih;
	if (k >= 1) {
		d.w = iw * k;
		d.h = ih * k;
	} else if ((long long)r.w * ih <= (long long)r.h * iw) {
		d.w = r.w;
		d.h = (int)(((long long)ih * r.w + iw / 2) / iw);
	} else {
		d.h = r.h;
		d.w = (int)(((long long)iw * r.h + ih / 2) / ih);
	}
	d.w = d.w < 1 ? 1 : d.w;
	d.h = d.h < 1 ? 1 : d.h;
	d.x = r.x + (r.w - d.w) / 2;
	d.y = r.y + (r.h - d.h) / 2;
	return d;
}

static int comp_draws(const struct scene *sc, int w, int h,
                      const int img[COMP_IMAGES][2], struct comp_draw *draw,
                      uint8_t *on_top) {
	struct rect screen = {0, 0, w, h};
	int top[SCENE_SHAPES], ntop = 0, n = 0;

	for (int i = 0; i < sc->ns; i++) {
		const struct sc_shape *s = &sc->s[i];
		int id = s->image;

		on_top[i] = 0;
		if (s->kind != SC_DRAW) {
			for (int j = 0; j < n && !on_top[i]; j++)
				on_top[i] = comp_meet(draw[j].clip, s->r);
			for (int j = 0; j < ntop && !on_top[i]; j++)
				on_top[i] = comp_meet(sc->s[top[j]].r, s->r);
			if (on_top[i])
				top[ntop++] = i;
			continue;
		}
		if (n == COMP_DRAWS || id < 1 || id >= COMP_IMAGES || img[id][0] < 1 ||
		    img[id][1] < 1)
			continue;
		draw[n].image = id;
		draw[n].fade = s->fade;
		draw[n].clip = comp_cut(s->r, screen);
		draw[n].dest = comp_fit(s, img[id][0], img[id][1]);
		if (!comp_empty(draw[n].clip))
			n++;
	}
	return n;
}

static int comp_layer_same(const struct comp *p, const struct scene *sc,
                           const uint8_t *on_top, int k) {
	const struct sc_layer *a = &p->l[k], *b = &sc->l[k];

	if (a->n != b->n)
		return 0;
	for (int i = 0; i < a->n; i++)
		if (!comp_shape_same(&p->s[a->first + i], &sc->s[b->first + i]) ||
		    p->on_top[a->first + i] != on_top[b->first + i])
			return 0;
	return 1;
}

static void comp_layers(struct comp *p, const struct scene *sc,
                        const uint8_t *on_top) {
	int n = sc->nl > p->nl ? sc->nl : p->nl;

	for (int k = 0; k < n; k++) {
		if (k < sc->nl && k < p->nl && comp_layer_same(p, sc, on_top, k))
			continue;
		if (k < p->nl)
			comp_dirty(p, p->l[k].box);
		if (k < sc->nl)
			comp_dirty(p, sc->l[k].box);
	}
}

static void comp_cells(struct comp *p, const struct scene *sc) {
	for (int y = 0; y < sc->rows; y++) {
		int x0 = -1, x1 = -1;

		for (int x = 0; x < sc->cols; x++) {
			size_t i = (size_t)y * (size_t)sc->cols + (size_t)x;

			if (sc->cell[i].cp == p->cell[i].cp &&
			    sc->cell[i].attr == p->cell[i].attr)
				continue;
			x0 = x0 < 0 ? x : x0;
			x1 = x;
		}
		if (x0 >= 0)
			comp_dirty(p, (struct rect){(x0 - 1) * sc->cw, y * sc->ch,
			                            (x1 - x0 + 3) * sc->cw, sc->ch});
	}
}

static uint32_t comp_color(const struct comp *p, struct sc_color c) {
	return c.tone == TONE_ARGB ? c.argb : p->tone[c.tone];
}

static void comp_shape(const struct comp *p, struct tdraw_canvas *c,
                       const struct sc_shape *s) {
	float x = (float)s->r.x, y = (float)s->r.y;
	float w = (float)s->r.w, h = (float)s->r.h;

	if (s->fill.tone != TONE_NONE) {
		struct tdraw_pen pen = {comp_color(p, s->fill), 0, 1};

		tdraw_rect(c, x, y, w, h, (float)s->radius, &pen);
	}
	if (s->line.tone != TONE_NONE && s->line_px > 0) {
		float lw = (float)s->line_px, half = lw / 2.0f;
		float rad = (float)s->radius > half ? (float)s->radius - half : 0.0f;
		struct tdraw_pen pen = {comp_color(p, s->line), lw, 1};

		tdraw_rect(c, x + half, y + half, w - lw, h - lw, rad, &pen);
	}
}

static void comp_icon(const struct comp *p, struct tdraw_canvas *c,
                      const struct sc_shape *s) {
	static uint8_t m[ICON_SCALED_MAX * ICON_SCALED_MAX];
	int px = s->r.w;
	uint32_t ink = comp_color(p, s->fill);

	if (!p->icons || px < 1 || px > ICON_SCALED_MAX || s->r.h != px ||
	    s->image < 0 || s->image >= ICON_COUNT)
		return;
	icons_scale(p->icons, s->image, px, m);
	for (int y = 0; y < px; y++)
		for (int x = 0; x < px;) {
			int x0;

			while (x < px && !m[y * px + x])
				x++;
			for (x0 = x; x < px && m[y * px + x]; x++)
				;
			if (x > x0)
				tdraw_fill(c, s->r.x + x0, s->r.y + y, x - x0, 1, ink);
		}
}

static size_t comp_utf8(char *b, uint32_t cp) {
	if (cp < 0x80) {
		b[0] = (char)cp;
		return 1;
	}
	if (cp < 0x800) {
		b[0] = (char)(0xc0 | cp >> 6);
		b[1] = (char)(0x80 | (cp & 0x3f));
		return 2;
	}
	if (cp < 0x10000) {
		b[0] = (char)(0xe0 | cp >> 12);
		b[1] = (char)(0x80 | (cp >> 6 & 0x3f));
		b[2] = (char)(0x80 | (cp & 0x3f));
		return 3;
	}
	b[0] = (char)(0xf0 | cp >> 18);
	b[1] = (char)(0x80 | (cp >> 12 & 0x3f));
	b[2] = (char)(0x80 | (cp >> 6 & 0x3f));
	b[3] = (char)(0x80 | (cp & 0x3f));
	return 4;
}

static void comp_glyphs(const struct comp *p, const struct scene *sc,
                        struct rect r) {
	uint32_t text = p->tone[TONE_TEXT], dim = p->tone[TONE_DIM];
	int y0 = r.y / sc->ch, y1 = (r.y + r.h - 1) / sc->ch;
	int x0 = r.x / sc->cw - 1, x1 = (r.x + r.w - 1) / sc->cw + 1;
	int dy = p->font_h > 0 && p->font_h < sc->ch ? (sc->ch - p->font_h) / 2 : 0;

	x0 = x0 < 0 ? 0 : x0;
	x1 = x1 >= sc->cols ? sc->cols - 1 : x1;
	y1 = y1 >= sc->rows ? sc->rows - 1 : y1;
	for (int y = y0; y <= y1; y++)
		for (int x = x0; x <= x1; x++) {
			struct sc_cell c =
			    sc->cell[(size_t)y * (size_t)sc->cols + (size_t)x];
			struct tdraw_font *f =
			    c.attr & SC_BOLD && p->bold ? p->bold : p->font;
			char b[4];

			if (!c.cp || c.cp == ' ' || !f)
				continue;
			tdraw_text(p->co, f, x * sc->cw, y * sc->ch + dy, b,
			           comp_utf8(b, c.cp), c.attr & SC_DIM ? dim : text);
		}
}

static void comp_region(struct comp *p, const struct scene *sc, struct rect r) {
	tdraw_clip(p->cu, r.x, r.y, r.w, r.h);
	tdraw_clip(p->co, r.x, r.y, r.w, r.h);
	tdraw_fill(p->cu, r.x, r.y, r.w, r.h, p->tone[TONE_BACKGROUND]);
	for (int y = r.y; y < r.y + r.h; y++)
		memset(p->over + (size_t)y * (size_t)p->w + (size_t)r.x, 0,
		       (size_t)r.w * sizeof(*p->over));
	for (int k = 0; k < sc->nl; k++)
		for (int i = sc->l[k].first; i < sc->l[k].first + sc->l[k].n; i++)
			if (sc->s[i].kind == SC_RECT && comp_meet(sc->s[i].r, r))
				comp_shape(p, p->on_top[i] ? p->co : p->cu, &sc->s[i]);
			else if (sc->s[i].kind == SC_ICON && comp_meet(sc->s[i].r, r))
				comp_icon(p, p->on_top[i] ? p->co : p->cu, &sc->s[i]);
	if (sc->cols > 0 && sc->rows > 0 && sc->cw > 0 && sc->ch > 0)
		comp_glyphs(p, sc, r);
	tdraw_unclip(p->cu);
	tdraw_unclip(p->co);
}

static int comp_grid(struct comp *p, const struct scene *sc) {
	size_t n = (size_t)sc->cols * (size_t)sc->rows;

	if (n > p->cap_cell) {
		struct sc_cell *c = realloc(p->cell, n * sizeof(*c));

		if (!c)
			return -1;
		p->cell = c;
		p->cap_cell = n;
	}
	p->cols = sc->cols;
	p->rows = sc->rows;
	p->cw = sc->cw;
	p->ch = sc->ch;
	return 0;
}

int comp_frame(struct comp *p, const struct scene *sc, int w, int h,
               const uint32_t *tone, const int img[COMP_IMAGES][2]) {
	struct comp_draw draw[COMP_DRAWS];
	uint8_t on_top[SCENE_SHAPES];
	int whole = p->fresh, ndraw;

	p->ndirty = 0;
	if (w != p->w || h != p->h || !p->under) {
		if (comp_buffers(p, w, h) < 0)
			return -1;
		whole = 1;
	}
	if (!p->under)
		return 0;
	if (sc->cols != p->cols || sc->rows != p->rows || sc->cw != p->cw ||
	    sc->ch != p->ch) {
		if (comp_grid(p, sc) < 0)
			return -1;
		whole = 1;
	}
	if (memcmp(tone, p->tone, sizeof(p->tone)))
		whole = 1;
	if (sc->icons != p->icons) {
		p->icons = sc->icons;
		whole = 1;
	}
	memset(draw, 0, sizeof(draw));
	ndraw = comp_draws(sc, w, h, img, draw, on_top);
	if (ndraw != p->ndraw ||
	    memcmp(draw, p->draw, (size_t)ndraw * sizeof(*draw)))
		whole = 1;
	if (!whole) {
		comp_cells(p, sc);
		comp_layers(p, sc, on_top);
	}
	memcpy(p->on_top, on_top, (size_t)sc->ns);
	memcpy(p->tone, tone, sizeof(p->tone));
	memcpy(p->draw, draw, sizeof(draw));
	p->ndraw = ndraw;
	if (sc->cols > 0 && sc->rows > 0)
		memcpy(p->cell, sc->cell,
		       (size_t)sc->cols * (size_t)sc->rows * sizeof(*p->cell));
	memcpy(p->s, sc->s, (size_t)sc->ns * sizeof(*p->s));
	memcpy(p->l, sc->l, (size_t)sc->nl * sizeof(*p->l));
	p->ns = sc->ns;
	p->nl = sc->nl;
	p->fresh = 0;
	if (whole) {
		p->ndirty = 0;
		comp_dirty(p, (struct rect){0, 0, w, h});
	}
	for (int i = 0; i < p->ndirty; i++)
		comp_region(p, sc, p->dirty[i]);
	return p->ndirty > 0;
}
