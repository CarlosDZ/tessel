#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "encode.h"
#include "png.h"

#define APC "\x1b_frost "
#define ST "\x1b\\"
#define OSC_LOOK "\x1b]22;"

static const char *const enc_looks[] = {"default", "crosshair", "move"};

static void buf_put(struct buf *b, const void *p, size_t n) {
	if (b->failed || !n)
		return;
	if (b->n + n > b->cap) {
		size_t cap = b->cap ? b->cap : 4096;
		char *q;

		while (cap < b->n + n)
			cap *= 2;
		if (!(q = realloc(b->p, cap))) {
			b->failed = 1;
			return;
		}
		b->p = q;
		b->cap = cap;
	}
	memcpy(b->p + b->n, p, n);
	b->n += n;
}

static void buf_str(struct buf *b, const char *s) { buf_put(b, s, strlen(s)); }

static void buf_fmt(struct buf *b, const char *fmt, ...) {
	char tmp[160];
	va_list ap;
	int n;

	va_start(ap, fmt);
	n = vsnprintf(tmp, sizeof(tmp), fmt, ap);
	va_end(ap);
	if (n > 0)
		buf_put(b, tmp, (size_t)n < sizeof(tmp) ? (size_t)n : sizeof(tmp) - 1);
}

void buf_free(struct buf *b) {
	free(b->p);
	memset(b, 0, sizeof(*b));
}

static void buf_utf8(struct buf *b, uint32_t cp) {
	unsigned char s[4];
	size_t n;

	if (cp < 0x80) {
		s[0] = (unsigned char)cp;
		n = 1;
	} else if (cp < 0x800) {
		s[0] = (unsigned char)(0xc0 | cp >> 6);
		s[1] = (unsigned char)(0x80 | (cp & 0x3f));
		n = 2;
	} else if (cp < 0x10000) {
		s[0] = (unsigned char)(0xe0 | cp >> 12);
		s[1] = (unsigned char)(0x80 | (cp >> 6 & 0x3f));
		s[2] = (unsigned char)(0x80 | (cp & 0x3f));
		n = 3;
	} else {
		s[0] = (unsigned char)(0xf0 | cp >> 18);
		s[1] = (unsigned char)(0x80 | (cp >> 12 & 0x3f));
		s[2] = (unsigned char)(0x80 | (cp >> 6 & 0x3f));
		s[3] = (unsigned char)(0x80 | (cp & 0x3f));
		n = 4;
	}
	buf_put(b, s, n);
}

static void buf_b64(struct buf *b, const uint8_t *p, size_t n) {
	static const char abc[] =
	    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	char out[4];

	for (size_t i = 0; i < n; i += 3) {
		uint32_t v = (uint32_t)p[i] << 16;
		size_t k = n - i < 3 ? n - i : 3;

		if (k > 1)
			v |= (uint32_t)p[i + 1] << 8;
		if (k > 2)
			v |= p[i + 2];
		out[0] = abc[v >> 18 & 63];
		out[1] = abc[v >> 12 & 63];
		out[2] = k > 1 ? abc[v >> 6 & 63] : '=';
		out[3] = k > 2 ? abc[v & 63] : '=';
		buf_put(b, out, 4);
	}
}

static int enc_px(long v, int cell) {
	long p = v * cell;

	return (int)(p >= 0 ? (p + 32) / 64 : -((-p + 32) / 64));
}

static long enc_unit(int px, int cell) {
	long v = (long)px * 64 / cell;

	for (long d = 0; d < 4; d++) {
		if (enc_px(v + d, cell) == px)
			return v + d;
		if (enc_px(v - d, cell) == px)
			return v - d;
	}
	return v;
}

static void buf_num(struct buf *b, long v) {
	long a = v < 0 ? -v : v, frac = (a % 64 * 100000 + 32) / 64;
	char f[8];
	int n;

	buf_fmt(b, " %s%ld", v < 0 ? "-" : "", a / 64);
	if (!frac)
		return;
	n = snprintf(f, sizeof(f), "%05ld", frac);
	while (n > 1 && f[n - 1] == '0')
		f[--n] = 0;
	buf_fmt(b, ".%s", f);
}

static void buf_rect(struct buf *b, const struct scene *sc, struct rect r) {
	long x = enc_unit(r.x, sc->cw), y = enc_unit(r.y, sc->ch);

	buf_num(b, x);
	buf_num(b, y);
	buf_num(b, enc_unit(r.x + r.w, sc->cw) - x);
	buf_num(b, enc_unit(r.y + r.h, sc->ch) - y);
}

static void buf_color(struct buf *b, const struct scene *sc,
                      struct sc_color c) {
	uint32_t argb = c.tone == TONE_ARGB ? c.argb : sc->tone[c.tone];

	buf_fmt(b, " #%06x%02x", (unsigned)(argb & 0xffffff),
	        (unsigned)(argb >> 24));
}

static int enc_cost(const struct sc_shape *s) {
	int n = 0;

	if (s->kind != SC_RECT)
		return 0;
	if (s->fill.tone != TONE_NONE)
		n += 9;
	if (s->line.tone != TONE_NONE && s->line_px > 0)
		n += 9;
	return n;
}

static int enc_icon_tone(int tone) {
	return tone == TONE_DIM ? 1 : tone == TONE_FOCUS ? 2 : 0;
}

static void enc_icon(struct buf *b, const struct scene *sc,
                     const struct sc_shape *s) {
	int px = icons_px(sc->ch), w = s->r.w;
	int col = s->image % ENC_ICON_COLS, row = s->image / ENC_ICON_COLS;

	buf_fmt(b, "; draw %d", SCENE_ICONS + enc_icon_tone(s->fill.tone));
	buf_rect(b, sc, s->r);
	buf_str(b, " scale");
	buf_num(b, (long)SCENE_UNIT * w / px);
	buf_str(b, " at");
	buf_num(b, enc_unit(-col * w, sc->cw));
	buf_num(b, enc_unit(-row * w, sc->ch));
}

static void enc_shape(struct buf *b, const struct scene *sc,
                      const struct sc_shape *s) {
	if (s->kind == SC_ICON) {
		enc_icon(b, sc, s);
		return;
	}
	if (s->kind == SC_DRAW) {
		buf_fmt(b, "; draw %d", s->image);
		buf_rect(b, sc, s->r);
		if (!s->scale)
			return;
		buf_str(b, " scale");
		buf_num(b, s->scale);
		buf_str(b, " at");
		buf_num(b, enc_unit(s->ix - s->r.x, sc->cw));
		buf_num(b, enc_unit(s->iy - s->r.y, sc->ch));
		if (s->fade > 0)
			buf_fmt(b, " alpha %d", 255 - s->fade);
		return;
	}
	buf_str(b, "; rect");
	buf_rect(b, sc, s->r);
	if (s->radius > 0) {
		buf_str(b, " radius");
		buf_num(b, enc_unit(s->radius, sc->cw));
	}
	if (s->fill.tone != TONE_NONE) {
		buf_str(b, " fill");
		buf_color(b, sc, s->fill);
	}
	if (s->line.tone != TONE_NONE && s->line_px > 0) {
		buf_str(b, " line");
		buf_color(b, sc, s->line);
		buf_fmt(b, " %d", s->line_px);
	}
}

static int enc_layer(struct buf *t, const struct scene *sc,
                     const struct sc_layer *ly, int id, int budget) {
	int pool = 0;

	buf_fmt(t, APC "layer %d below", id);
	for (int i = ly->first; i < ly->first + ly->n; i++) {
		int cost = enc_cost(&sc->s[i]);

		if (pool + cost > budget)
			break;
		pool += cost;
		enc_shape(t, sc, &sc->s[i]);
	}
	buf_str(t, ST);
	return pool;
}

void enc_init(struct enc *e) {
	memset(e, 0, sizeof(*e));
	view_init(&e->canvas);
	view_init(&e->preview);
	e->fresh = 1;
}

static void enc_forget(struct enc *e) {
	for (int l = 0; l < SCENE_LAYERS; l++) {
		free(e->layer[l]);
		e->layer[l] = NULL;
		e->len[l] = 0;
		e->pool[l] = 0;
	}
}

void enc_free(struct enc *e) {
	enc_forget(e);
	free(e->grid);
	view_free(&e->canvas);
	view_free(&e->preview);
	memset(e, 0, sizeof(*e));
}

void enc_reset(struct enc *e) { e->fresh = 1; }

void enc_start(struct buf *b) {
	buf_str(b, "\x1b[?1049h\x1b[?25l\x1b[?7l\x1b[?1003h\x1b[?1006h"
	           "\x1b[?1016h\x1b[?2004h\x1b[>1u\x1b[0m\x1b[2J");
}

void enc_ask_cell(struct buf *b) { buf_str(b, "\x1b[16t"); }

void enc_stop(struct buf *b) {
	buf_fmt(b,
	        APC "image %d drop" ST APC "image %d drop" ST APC
	            "image %d drop" ST APC "image %d drop" ST APC
	            "image %d drop" ST APC "clear" ST,
	        SCENE_CANVAS, SCENE_PREVIEW, SCENE_CHECKER, SCENE_REF, SCENE_TRACE);
	for (int t = 0; t < SCENE_ICON_TONES; t++)
		buf_fmt(b, APC "image %d drop" ST, SCENE_ICONS + t);
	buf_fmt(b, OSC_LOOK "%s" ST, enc_looks[LOOK_ARROW]);
	buf_str(b, "\x1b[<u\x1b[?2004l\x1b[?1016l\x1b[?1006l\x1b[?1003l"
	           "\x1b[?7h\x1b[0m\x1b[?25h\x1b[?1049l");
}

static int enc_grid(struct enc *e, const struct scene *sc, struct buf *b) {
	size_t n = (size_t)sc->cols * (size_t)sc->rows;

	if (!e->fresh && sc->cols == e->cols && sc->rows == e->rows)
		return 0;
	if (n > e->cap_grid) {
		struct sc_cell *g = realloc(e->grid, n * sizeof(*g));

		if (!g)
			return -1;
		e->grid = g;
		e->cap_grid = n;
	}
	for (size_t i = 0; i < n; i++)
		e->grid[i] = (struct sc_cell){' ', 0};
	e->cols = sc->cols;
	e->rows = sc->rows;
	enc_forget(e);
	buf_str(b, "\x1b[0m\x1b[2J");
	e->attr = -1;
	e->fresh = 0;
	e->back = sc->tone[TONE_BACKGROUND];
	buf_fmt(b, "\x1b[H" APC "layer %d below; rect 0 0", ENC_BACK);
	buf_num(b, (long)sc->cols * 64);
	buf_num(b, (long)sc->rows * 64);
	buf_str(b, " fill");
	buf_color(b, sc, (struct sc_color){TONE_BACKGROUND, 0});
	buf_str(b, ST);
	return 0;
}

static void enc_ink(struct buf *b, uint32_t argb) {
	buf_fmt(b, "\x1b[38;2;%u;%u;%um", (unsigned)(argb >> 16 & 0xff),
	        (unsigned)(argb >> 8 & 0xff), (unsigned)(argb & 0xff));
}

static void enc_cells(struct enc *e, const struct scene *sc, struct buf *b) {
	if (e->ink[0] != sc->tone[TONE_TEXT] || e->ink[1] != sc->tone[TONE_DIM]) {
		e->ink[0] = sc->tone[TONE_TEXT];
		e->ink[1] = sc->tone[TONE_DIM];
		e->attr = -1;
		for (size_t i = 0; i < (size_t)sc->cols * (size_t)sc->rows; i++)
			e->grid[i] = (struct sc_cell){0, 0};
	}
	for (int y = 0; y < sc->rows; y++) {
		int at = -1;

		for (int x = 0; x < sc->cols; x++) {
			size_t i = (size_t)y * (size_t)sc->cols + (size_t)x;
			struct sc_cell c = sc->cell[i];

			if (c.cp == e->grid[i].cp && c.attr == e->grid[i].attr)
				continue;
			if (at != x)
				buf_fmt(b, "\x1b[%d;%dH", y + 1, x + 1);
			if (c.attr != e->attr) {
				buf_str(b, "\x1b[0m");
				if (c.attr & SC_BOLD)
					buf_str(b, "\x1b[1m");
				enc_ink(b, e->ink[c.attr & SC_DIM ? 1 : 0]);
				e->attr = c.attr;
			}
			buf_utf8(b, c.cp);
			e->grid[i] = c;
			at = x + 1;
		}
	}
}

static void enc_colors(const struct view *v, int img, struct buf *b) {
	int first = -1, last = -1;

	for (int i = 0; i < TTOAP_PALETTE_MAX; i++)
		if (view_pal_changed(v, i)) {
			first = first < 0 ? i : first;
			last = i;
		}
	if (first < 0)
		return;
	buf_fmt(b, APC "image %d colors %d", img, first);
	for (int i = first; i <= last; i++) {
		const struct doc_color *c = &v->pal[i];

		if (c->c.kind == TTOA_TERMINAL)
			buf_fmt(b, " color%u", (unsigned)c->c.ref);
		else if (c->c.kind == TTOA_NAMED)
			buf_fmt(b, " %s", c->name);
		else
			buf_str(b, " ");
		buf_fmt(b, "#%02x%02x%02x%02x", c->c.r, c->c.g, c->c.b, c->c.alpha);
	}
	buf_str(b, ST);
}

static int enc_zone(const struct view *v, int img, struct rect z,
                    struct buf *b) {
	uint8_t *tmp = malloc((size_t)z.w * (size_t)z.h);

	if (!tmp)
		return -1;
	for (int y = 0; y < z.h; y++)
		memcpy(tmp + (size_t)y * (size_t)z.w,
		       v->px + (size_t)(z.y + y) * (size_t)v->w + (size_t)z.x,
		       (size_t)z.w);
	buf_fmt(b, APC "image %d zone %d %d %d %d ", img, z.x, z.y, z.w, z.h);
	buf_b64(b, tmp, (size_t)z.w * (size_t)z.h);
	buf_str(b, ST);
	free(tmp);
	return 0;
}

static int enc_view(struct view *v, int img, const struct doc *d, int f,
                    const struct theme *other, struct buf *b) {
	if (f < 0 || f >= d->nframes)
		return 0;
	if (view_update(v, d, f, other) < 0)
		return -1;
	if (v->fresh) {
		buf_fmt(b, APC "image %d canvas %d %d" ST, img, v->w, v->h);
		v->fresh = 0;
	}
	enc_colors(v, img, b);
	for (int i = 0; i < v->nzone; i++)
		if (enc_zone(v, img, v->zone[i], b) < 0) {
			view_reset(v);
			return -1;
		}
	return 0;
}

static int enc_checker(struct enc *e, const struct scene *sc, struct buf *b) {
	int w = sc->checker_w < 2048 ? sc->checker_w : 2048;
	int h = sc->checker_h < 2048 ? sc->checker_h : 2048;
	int band = VIEW_ZONE_PX / (w > 0 ? w : 1);
	int resize = w != e->checker_w || h != e->checker_h;
	uint8_t *row;

	if (w < 1 || h < 1)
		return 0;
	if (resize)
		buf_fmt(b, APC "image %d canvas %d %d" ST, SCENE_CHECKER, w, h);
	if (resize || sc->checker[0] != e->checker[0] ||
	    sc->checker[1] != e->checker[1]) {
		buf_fmt(b, APC "image %d colors 1", SCENE_CHECKER);
		for (int i = 0; i < 2; i++)
			buf_fmt(b, " #%06x%02x", (unsigned)(sc->checker[i] & 0xffffff),
			        (unsigned)(sc->checker[i] >> 24));
		buf_str(b, ST);
		e->checker[0] = sc->checker[0];
		e->checker[1] = sc->checker[1];
	}
	if (!resize)
		return 0;
	if (!(row = malloc((size_t)w * (size_t)band)))
		return -1;
	for (int y = 0; y < h; y += band) {
		int n = h - y < band ? h - y : band;

		for (int k = 0; k < n; k++)
			for (int x = 0; x < w; x++)
				row[(size_t)k * (size_t)w + (size_t)x] =
				    (uint8_t)(1 + ((x + y + k) & 1));
		buf_fmt(b, APC "image %d zone 0 %d %d %d ", SCENE_CHECKER, y, w, n);
		buf_b64(b, row, (size_t)w * (size_t)n);
		buf_str(b, ST);
	}
	free(row);
	e->checker_w = w;
	e->checker_h = h;
	return 0;
}

static int enc_icons(struct enc *e, const struct scene *sc, struct buf *b) {
	int px = icons_px(sc->ch),
	    rows = (ICON_COUNT + ENC_ICON_COLS - 1) / ENC_ICON_COLS;
	int w = ENC_ICON_COLS * px, h = rows * px, band;
	uint32_t ink[SCENE_ICON_TONES] = {sc->tone[TONE_TEXT], sc->tone[TONE_DIM],
	                                  sc->tone[TONE_FOCUS]};
	int resize = px != e->icon_px || sc->icons != e->icons;
	uint8_t *img, m[ICON_SCALED_MAX * ICON_SCALED_MAX];

	if (!sc->icons)
		return 0;
	for (int t = 0; t < SCENE_ICON_TONES; t++) {
		if (resize)
			buf_fmt(b, APC "image %d canvas %d %d" ST, SCENE_ICONS + t, w, h);
		if (resize || ink[t] != e->icon_ink[t])
			buf_fmt(b, APC "image %d colors 1 #%06x%02x" ST, SCENE_ICONS + t,
			        (unsigned)(ink[t] & 0xffffff), (unsigned)(ink[t] >> 24));
		e->icon_ink[t] = ink[t];
	}
	if (!resize)
		return 0;
	if (!(img = calloc((size_t)w * (size_t)h, 1)))
		return -1;
	for (int i = 0; i < ICON_COUNT; i++) {
		int ox = i % ENC_ICON_COLS * px, oy = i / ENC_ICON_COLS * px;

		icons_scale(sc->icons, i, px, m);
		for (int y = 0; y < px; y++)
			for (int x = 0; x < px; x++)
				img[(size_t)(oy + y) * (size_t)w + (size_t)(ox + x)] =
				    m[y * px + x];
	}
	band = VIEW_ZONE_PX / w;
	for (int t = 0; t < SCENE_ICON_TONES; t++)
		for (int y = 0; y < h; y += band) {
			int n = h - y < band ? h - y : band;

			buf_fmt(b, APC "image %d zone 0 %d %d %d ", SCENE_ICONS + t, y, w,
			        n);
			buf_b64(b, img + (size_t)y * (size_t)w, (size_t)w * (size_t)n);
			buf_str(b, ST);
		}
	free(img);
	e->icons = sc->icons;
	e->icon_px = px;
	return 0;
}

static void enc_send(int img, const uint8_t *p, size_t n, struct buf *b) {
	for (size_t at = 0; at < n || !at; at += ENC_PART) {
		size_t k = n - at < ENC_PART ? n - at : ENC_PART;

		buf_fmt(b, APC "image %d %s ", img, at + k < n ? "part" : "data");
		buf_b64(b, p + at, k);
		buf_str(b, ST);
		if (at + k >= n)
			break;
	}
}

static int enc_png(int img, const uint32_t *argb, int w, int h, struct buf *b) {
	struct png p;
	void *out = NULL;
	size_t len = 0;
	int rc = png_begin(&p, w, h, NULL, 0, 0, 0);

	if (rc == 0)
		rc = png_frame(&p, NULL, argb, 0);
	if (rc == 0)
		rc = png_end(&p, &out, &len);
	png_free(&p);
	if (rc < 0)
		return rc;
	enc_send(img, out, len, b);
	free(out);
	return 0;
}

static int enc_images(struct enc *e, const struct scene *sc, struct buf *b) {
	int sent = 0;

	if (sc->ref && !sc->ref->bad && sc->ref->serial != e->ref_serial) {
		if (sc->ref->raw)
			enc_send(SCENE_REF, sc->ref->raw, sc->ref->nraw, b);
		else if (enc_png(SCENE_REF, sc->ref->im.argb, sc->ref->im.w,
		                 sc->ref->im.h, b) == -1)
			return -1;
		e->ref_serial = sc->ref->serial;
		sent = 1;
	}
	if (sc->trace && sc->trace_serial != e->trace_serial) {
		if (enc_png(SCENE_TRACE, sc->trace, sc->trace_w, sc->trace_h, b) == -1)
			return -1;
		e->trace_serial = sc->trace_serial;
		sent = 1;
	}
	for (int l = 0; sent && l < SCENE_LAYERS; l++)
		e->len[l] = 0;
	return 0;
}

static int enc_overlap(struct rect a, struct rect b) {
	return a.w > 0 && b.w > 0 && a.x < b.x + b.w && b.x < a.x + a.w &&
	       a.y < b.y + b.h && b.y < a.y + a.h;
}

static int enc_layers(struct enc *e, const struct scene *sc, struct buf *b) {
	struct rect moved[SCENE_LAYERS];
	struct buf t = {NULL, 0, 0, 0};
	int nm = 0, total = 0;

	for (int l = 0; l < SCENE_LAYERS; l++)
		total += e->pool[l];
	for (int l = 0; l < SCENE_LAYERS; l++) {
		const struct sc_layer *ly = l < sc->nl ? &sc->l[l] : NULL;
		int pool = 0, send;
		char *keep;

		t.n = 0;
		if (ly && ly->n)
			pool = enc_layer(&t, sc, ly, l + 1, ENC_POOL - total + e->pool[l]);
		if (t.failed)
			break;
		if (!t.n) {
			if (e->layer[l])
				buf_fmt(b, APC "delete %d" ST, l + 1);
			total -= e->pool[l];
			free(e->layer[l]);
			e->layer[l] = NULL;
			e->len[l] = 0;
			e->pool[l] = 0;
			continue;
		}
		send =
		    !e->layer[l] || e->len[l] != t.n || memcmp(e->layer[l], t.p, t.n);
		for (int k = 0; !send && k < nm; k++)
			send = enc_overlap(moved[k], ly->box);
		if (!send)
			continue;
		if (!(keep = malloc(t.n))) {
			t.failed = 1;
			break;
		}
		memcpy(keep, t.p, t.n);
		buf_str(b, "\x1b[H");
		buf_put(b, t.p, t.n);
		free(e->layer[l]);
		e->layer[l] = keep;
		e->len[l] = t.n;
		total += pool - e->pool[l];
		e->pool[l] = pool;
		e->box[l] = ly->box;
		moved[nm++] = ly->box;
	}
	if (t.failed)
		b->failed = 1;
	buf_free(&t);
	return b->failed ? -1 : 0;
}

int enc_frame(struct enc *e, const struct scene *sc, const struct doc *d,
              const struct theme *other, struct buf *b) {
	if (e->back != sc->tone[TONE_BACKGROUND])
		e->fresh = 1;
	if (enc_grid(e, sc, b) < 0)
		return -1;
	enc_cells(e, sc, b);
	if (d &&
	    enc_view(&e->canvas, SCENE_CANVAS, d, sc->canvas_frame, other, b) < 0)
		return -1;
	if (d && sc->preview_frame >= 0 &&
	    enc_view(&e->preview, SCENE_PREVIEW, d, sc->preview_frame, other, b) <
	        0)
		return -1;
	if (enc_checker(e, sc, b) < 0 || enc_images(e, sc, b) < 0 ||
	    enc_icons(e, sc, b) < 0)
		return -1;
	if (sc->look != e->look && sc->look >= 0 && sc->look <= LOOK_MOVE) {
		buf_fmt(b, OSC_LOOK "%s" ST, enc_looks[sc->look]);
		e->look = sc->look;
	}
	return enc_layers(e, sc, b) < 0 || b->failed ? -1 : 0;
}
