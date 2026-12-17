#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "icons.h"
#include "scene.h"

static const struct {
	const char *name, *system;
	uint32_t argb;
} sc_tones[TONE_ARGB] = {
    [TONE_BACKGROUND] = {"tessel.background", NULL, 0xff1c1c1cu},
    [TONE_SURFACE] = {"tessel.surface", NULL, 0xff262626u},
    [TONE_RAISED] = {"tessel.raised", NULL, 0xff333333u},
    [TONE_TEXT] = {"tessel.text", NULL, 0xffd4d4d4u},
    [TONE_DIM] = {"tessel.dim", NULL, 0xff8c8c8cu},
    [TONE_BORDER] = {"tessel.border", NULL, 0xff404040u},
    [TONE_FOCUS] = {"tessel.focus", "focus", 0xff5c96ffu},
    [TONE_ACCENT] = {"tessel.accent", "accent", 0xff66dc5cu},
    [TONE_ALERT] = {"tessel.alert", "alert", 0xffff1712u},
    [TONE_GRID] = {"tessel.grid", NULL, 0xff5e5e5eu},
};

void scene_tones(const struct theme *t, uint32_t *tone) {
	tone[TONE_NONE] = 0;
	for (int i = 1; i < TONE_ARGB; i++) {
		uint32_t v = sc_tones[i].argb;

		if (sc_tones[i].system)
			v = theme_get(t, sc_tones[i].system, v);
		tone[i] = theme_get(t, sc_tones[i].name, v);
	}
}

void scene_init(struct scene *sc) { memset(sc, 0, sizeof(*sc)); }

void scene_free(struct scene *sc) {
	free(sc->cell);
	sc->cell = NULL;
	sc->cap_cell = 0;
}

static struct sc_color sc_tone(int tone) { return (struct sc_color){tone, 0}; }

static struct sc_color sc_argb(uint32_t argb) {
	return (struct sc_color){TONE_ARGB, argb};
}

static struct rect sc_px(const struct scene *sc, struct rect r) {
	return (struct rect){r.x * sc->cw, r.y * sc->ch, r.w * sc->cw,
	                     r.h * sc->ch};
}

static struct rect sc_clip(struct rect r, struct rect b) {
	int x0 = r.x > b.x ? r.x : b.x, y0 = r.y > b.y ? r.y : b.y;
	int x1 = r.x + r.w < b.x + b.w ? r.x + r.w : b.x + b.w;
	int y1 = r.y + r.h < b.y + b.h ? r.y + r.h : b.y + b.h;

	if (x1 <= x0 || y1 <= y0)
		return (struct rect){0, 0, 0, 0};
	return (struct rect){x0, y0, x1 - x0, y1 - y0};
}

static struct rect sc_inset(struct rect r, int n) {
	if (r.w <= 2 * n || r.h <= 2 * n)
		return r;
	return (struct rect){r.x + n, r.y + n, r.w - 2 * n, r.h - 2 * n};
}

static struct sc_shape *sc_add(struct scene *sc, int kind, struct rect r) {
	static struct sc_shape spare;
	struct sc_shape *s;

	if (sc->ns == SCENE_SHAPES || !sc->nl || r.w < 1 || r.h < 1) {
		sc->dropped += r.w > 0 && r.h > 0;
		return &spare;
	}
	s = &sc->s[sc->ns++];
	memset(s, 0, sizeof(*s));
	s->kind = kind;
	s->r = r;
	sc->l[sc->nl - 1].n++;
	return s;
}

static void sc_fill(struct scene *sc, struct rect r, struct sc_color c) {
	sc_add(sc, SC_RECT, r)->fill = c;
}

static void sc_box(struct scene *sc, struct rect r, struct sc_color fill,
                   struct sc_color line, int px) {
	struct sc_shape *s = sc_add(sc, SC_RECT, r);

	s->fill = fill;
	s->line = line;
	s->line_px = px;
}

static int sc_radius(const struct scene *sc) {
	return sc->ch / 4 > 2 ? sc->ch / 4 : 2;
}

static int sc_gap(const struct scene *sc) {
	return sc->ch / 12 > 1 ? sc->ch / 12 : 1;
}

static void sc_round(struct scene *sc, struct rect r, struct sc_color fill,
                     struct sc_color line, int radius) {
	struct sc_shape *s = sc_add(sc, SC_RECT, r);

	s->fill = fill;
	s->line = line;
	s->line_px = line.tone != TONE_NONE;
	s->radius = radius;
}

static void sc_pill(struct scene *sc, struct rect r, int tone) {
	int g = sc_gap(sc);

	if (r.w > 2 && r.h > 2 * g + 2)
		r = (struct rect){r.x + 1, r.y + g, r.w - 2, r.h - 2 * g};
	sc_round(sc, r, sc_tone(tone), sc_tone(TONE_NONE), sc_radius(sc));
}

static void sc_icon_at(struct scene *sc, struct rect r, int icon, int tone) {
	struct sc_shape *s = sc_add(sc, SC_ICON, r);

	s->image = icon;
	s->fill = sc_tone(tone);
}

static void sc_icon_in(struct scene *sc, struct rect r, int icon, int tone) {
	int px = icons_px(r.w < r.h ? r.w : r.h);

	sc_icon_at(
	    sc, (struct rect){r.x + (r.w - px) / 2, r.y + (r.h - px) / 2, px, px},
	    icon, tone);
}

static void sc_icon(struct scene *sc, struct rect cells, int icon, int tone) {
	sc_icon_in(sc, sc_px(sc, cells), icon, tone);
}

static void sc_outline(struct scene *sc, struct rect r, struct rect clip,
                       struct sc_color c) {
	struct rect side[4] = {
	    {r.x, r.y, r.w, 1},
	    {r.x, r.y + r.h - 1, r.w, 1},
	    {r.x, r.y, 1, r.h},
	    {r.x + r.w - 1, r.y, 1, r.h},
	};

	for (int i = 0; i < 4; i++)
		sc_fill(sc, sc_clip(side[i], clip), c);
}

static void sc_layer(struct scene *sc) {
	if (sc->nl == SCENE_LAYERS)
		return;
	sc->l[sc->nl].first = sc->ns;
	sc->l[sc->nl].n = 0;
	sc->nl++;
}

static void sc_put(struct scene *sc, int x, int y, uint32_t cp, int attr) {
	if (x < 0 || y < 0 || x >= sc->cols || y >= sc->rows)
		return;
	sc->cell[(size_t)y * (size_t)sc->cols + (size_t)x] =
	    (struct sc_cell){cp, (uint8_t)attr};
}

static const char *sc_next(const char *s, uint32_t *cp) {
	const unsigned char *p = (const unsigned char *)s;
	int n = *p < 0x80 ? 0 : *p >> 5 == 6 ? 1 : *p >> 4 == 14 ? 2 : 3;
	uint32_t c = n == 0 ? *p : n == 1 ? *p & 0x1f : n == 2 ? *p & 0x0f : *p & 7;

	if (*p >= 0x80 && *p < 0xc0) {
		*cp = 0xfffd;
		return s + 1;
	}
	for (int i = 1; i <= n; i++) {
		if ((p[i] & 0xc0) != 0x80) {
			*cp = 0xfffd;
			return s + i;
		}
		c = c << 6 | (p[i] & 0x3f);
	}
	*cp = c < 0x20 ? 0xfffd : c;
	return s + n + 1;
}

static int sc_len(const char *s) {
	int n = 0;
	uint32_t cp;

	while (s && *s) {
		s = sc_next(s, &cp);
		n++;
	}
	return n;
}

static int sc_text(struct scene *sc, int x, int y, int w, const char *s,
                   int attr) {
	int n = 0;
	uint32_t cp;

	while (s && *s && n < w) {
		s = sc_next(s, &cp);
		sc_put(sc, x + n++, y, cp, attr);
	}
	return n;
}

static void sc_tail(struct scene *sc, int x, int y, int w, const char *s,
                    int attr) {
	int skip = sc_len(s) - w;
	uint32_t cp;

	while (skip-- > 0)
		s = sc_next(s, &cp);
	sc_text(sc, x, y, w, s, attr);
}

static void sc_right(struct scene *sc, struct rect r, const char *s, int attr) {
	int n = sc_len(s);

	sc_text(sc, r.x + r.w - 1 - n, r.y, n, s, attr);
}

static void sc_center(struct scene *sc, struct rect r, const char *s,
                      int attr) {
	int n = sc_len(s);

	if (n > r.w)
		n = r.w;
	sc_text(sc, r.x + (r.w - n) / 2, r.y + (r.h - 1) / 2, n, s, attr);
}

static void sc_blank(struct scene *sc, struct rect r) {
	for (int y = r.y; y < r.y + r.h; y++)
		for (int x = r.x; x < r.x + r.w; x++)
			sc_put(sc, x, y, ' ', 0);
}

static const char *sc_tx(const struct app *a, int text) {
	return text >= 0 ? text_get(&a->text, text) : "";
}

static const char *sc_name(const struct app *a, const struct item *it) {
	return it->str ? it->str : sc_tx(a, it->text);
}

static int sc_attr(const struct item *it) {
	return it->flags & IT_OFF ? SC_DIM : 0;
}

static void sc_on(struct scene *sc, const struct item *it) {
	if (it->flags & (IT_ON | IT_HOT))
		sc_pill(sc, sc_px(sc, it->r),
		        it->flags & IT_ON ? TONE_FOCUS : TONE_RAISED);
}

static int sc_ink(const struct item *it, int lit) {
	if (it->flags & IT_OFF)
		return TONE_DIM;
	return lit && (it->flags & IT_ON) ? TONE_FOCUS : TONE_TEXT;
}

static void sc_lit(struct scene *sc, const struct item *it) {
	if (it->flags & (IT_ON | IT_HOT))
		sc_pill(sc, sc_px(sc, it->r), TONE_RAISED);
}

static void sc_hot(struct scene *sc, const struct item *it) {
	if (it->flags & IT_HOT)
		sc_pill(sc, sc_px(sc, it->r), TONE_RAISED);
}

static void sc_area(struct scene *sc, const struct item *it) {
	struct rect r = sc_px(sc, it->r);

	sc_blank(sc, it->r);
	switch (it->a) {
	case AREA_PANEL:
		sc_fill(sc, r, sc_tone(TONE_BACKGROUND));
		sc_round(sc, sc_inset(r, sc_gap(sc)), sc_tone(TONE_SURFACE),
		         sc_tone(TONE_BORDER), sc_radius(sc));
		break;
	case AREA_POPUP:
		sc_round(sc, r, sc_tone(TONE_SURFACE), sc_tone(TONE_BORDER),
		         sc_radius(sc));
		break;
	case AREA_DIALOG:
		sc_round(sc, r, sc_tone(TONE_SURFACE), sc_tone(TONE_FOCUS),
		         sc_radius(sc));
		break;
	case AREA_BANNER:
		sc_fill(sc, r, sc_tone(TONE_ACCENT));
		break;
	default:
		sc_fill(sc, r, sc_tone(TONE_SURFACE));
		break;
	}
}

static void sc_button(struct scene *sc, const struct app *a,
                      const struct item *it, int icon) {
	int x = it->r.x + 1, attr = sc_attr(it), alone = !(it->flags & IT_NAME);

	if (alone)
		sc_lit(sc, it);
	else
		sc_on(sc, it);
	if (it->act == ACT_PLAY && (it->flags & IT_ON))
		icon = ICON_PAUSE;
	if (it->flags & IT_ICON) {
		sc_icon(sc, alone ? it->r : (struct rect){x, it->r.y, 3, 1}, icon,
		        sc_ink(it, alone));
		x += 4;
	}
	if (it->flags & IT_NAME)
		sc_text(sc, x, it->r.y, it->r.x + it->r.w - x, sc_tx(a, it->text),
		        attr);
}

static void sc_check(struct scene *sc, const struct item *it) {
	struct rect r = sc_px(sc, it->r);
	int side =
	    sc->ch * 5 / 8 < 2 * sc->cw - 4 ? sc->ch * 5 / 8 : 2 * sc->cw - 4;
	int on = it->flags & IT_ON;

	r = (struct rect){r.x + 1, r.y + (r.h - side) / 2, side, side};
	sc_round(sc, r, sc_tone(on ? TONE_FOCUS : TONE_NONE),
	         sc_tone(on ? TONE_NONE : TONE_DIM), side / 4);
	if (on)
		sc_icon_in(sc, r, ICON_CHECK, TONE_TEXT);
}

static void sc_swatch(struct scene *sc, const struct app *a,
                      const struct item *it) {
	struct rect r = sc_inset(sc_px(sc, it->r), 1);
	int cur = it->b < 0 && it->a == a->ed.color[0],
	    alt = it->b < 0 && it->a == a->ed.color[1];
	struct sc_color line = sc_tone(TONE_BORDER);

	if (it->flags & IT_ON)
		line = sc_tone(TONE_ACCENT);
	if (cur || alt)
		line = sc_tone(cur ? TONE_TEXT : TONE_DIM);
	sc_box(sc, r, sc_argb(it->argb), line,
	       cur || alt || (it->flags & IT_ON) ? 2 : (it->argb >> 24) < 255);
	sc->s[sc->ns - 1].radius = sc->ch / 8;
}

static void sc_slider(struct scene *sc, const struct app *a,
                      const struct item *it) {
	struct rect r = sc_px(sc, it->r);
	int lo, hi, t = sc->ch / 6 < 2 ? 2 : sc->ch / 6, k = sc->ch / 2;
	int n = sc_len(it->str), w = r.w - ((n > 3 ? n : 3) + 1) * sc->cw;
	int filled, ty = r.y + (r.h - t) / 2;

	if (w < k)
		w = r.w > k ? r.w - k : r.w;
	app_prop_range(a, it->a, &lo, &hi);
	filled = hi > lo ? (int)((long)(w - k) * (it->b - lo) / (hi - lo)) : 0;
	filled = filled < 0 ? 0 : filled;
	sc_round(sc, (struct rect){r.x, ty, w, t}, sc_tone(TONE_BORDER),
	         sc_tone(TONE_NONE), t / 2);
	sc_round(sc, (struct rect){r.x, ty, filled + k / 2, t},
	         sc_tone(TONE_ACCENT), sc_tone(TONE_NONE), t / 2);
	sc_round(sc, (struct rect){r.x + filled, r.y + (r.h - k) / 2, k, k},
	         sc_tone(TONE_TEXT), sc_tone(TONE_NONE), k / 2);
	sc_right(sc, it->r, it->str, 0);
}

static void sc_frame(struct scene *sc, const struct app *a,
                     const struct item *it) {
	char buf[64];
	const char *args[1];
	char num[16];

	sc_round(sc, sc_inset(sc_px(sc, it->r), sc_gap(sc)),
	         sc_tone(it->flags & IT_ON    ? TONE_FOCUS
	                 : it->flags & IT_HOT ? TONE_RAISED
	                                      : TONE_NONE),
	         sc_tone(it->flags & IT_ON ? TONE_NONE : TONE_BORDER),
	         sc_radius(sc));
	sc_text(sc, it->r.x + 1, it->r.y, it->r.w - 2, it->str, 0);
	if (it->r.h < 2)
		return;
	snprintf(num, sizeof(num), "%d", it->b);
	args[0] = num;
	text_fill(buf, sizeof(buf), sc_tx(a, it->text), args, 1);
	sc_text(sc, it->r.x + 1, it->r.y + 1, it->r.w - 2, buf, SC_DIM);
}

static void sc_anim(struct scene *sc, const struct app *a,
                    const struct item *it) {
	char buf[64], num[16];
	const char *args[1];
	int x = it->r.x + 1, end = it->r.x + it->r.w - 1;

	sc_on(sc, it);
	if (!it->str) {
		sc_text(sc, x, it->r.y, end - x, sc_tx(a, it->text), 0);
		return;
	}
	if (it->flags & IT_ICON) {
		sc_icon(sc, (struct rect){x, it->r.y, 3, 1}, ICON_LOOP, TONE_TEXT);
		x += 4;
	}
	snprintf(num, sizeof(num), "%d", it->b);
	args[0] = num;
	text_fill(buf, sizeof(buf), sc_tx(a, it->text), args, 1);
	end -= sc_len(buf) + 1;
	sc_text(sc, x, it->r.y, end - x, it->str, 0);
	sc_right(sc, it->r, buf, SC_DIM);
}

static void sc_template(struct scene *sc, const struct app *a,
                        const struct item *it) {
	char num[2][16], size[48];
	const char *args[] = {num[0], num[1]};
	int w, h, n;

	sc_on(sc, it);
	if (app_template_size(a, it->a, it->b, &w, &h) < 0)
		return;
	snprintf(num[0], sizeof(num[0]), "%d", w);
	snprintf(num[1], sizeof(num[1]), "%d", h);
	text_fill(size, sizeof(size), sc_tx(a, TEXT_TEMPLATE_SIZE), args, 2);
	n = it->a == TEMPLATE_COMMON ? 0 : sc_len(size);
	sc_text(sc, it->r.x + 1, it->r.y, it->r.w - 4 - n, it->str, sc_attr(it));
	if (n)
		sc_right(sc, it->r, size, SC_DIM);
}

static void sc_field(struct scene *sc, const struct item *it) {
	struct rect r = sc_px(sc, it->r);
	int on = it->flags & IT_ON, w = it->r.w - 2, n = sc_len(it->str);

	sc_round(sc, r, sc_tone(TONE_BACKGROUND),
	         sc_tone(on ? TONE_FOCUS : TONE_BORDER), sc_radius(sc));
	sc_tail(sc, it->r.x + 1, it->r.y, w, it->str, 0);
	if (on)
		sc_fill(sc,
		        (struct rect){r.x + (1 + (n < w ? n : w)) * sc->cw,
		                      r.y + sc->ch / 8, 2, sc->ch - sc->ch / 4},
		        sc_tone(TONE_TEXT));
}

static void sc_lines(struct scene *sc, struct rect vis, int ox, int oy,
                     int step, int w, int h, struct sc_color c) {
	int x0, x1, y0, y1;

	if (step < 4 || !vis.w)
		return;
	x0 = (vis.x - ox + step - 1) / step;
	x1 = (vis.x + vis.w - 1 - ox) / step;
	y0 = (vis.y - oy + step - 1) / step;
	y1 = (vis.y + vis.h - 1 - oy) / step;
	x0 = x0 < 1 ? 1 : x0;
	y0 = y0 < 1 ? 1 : y0;
	x1 = x1 > w - 1 ? w - 1 : x1;
	y1 = y1 > h - 1 ? h - 1 : y1;
	if ((x1 - x0 + 1) + (y1 - y0 + 1) > SCENE_LINES)
		return;
	for (int x = x0; x <= x1; x++)
		sc_fill(sc, (struct rect){ox + x * step, vis.y, 1, vis.h}, c);
	for (int y = y0; y <= y1; y++)
		sc_fill(sc, (struct rect){vis.x, oy + y * step, vis.w, 1}, c);
}

static void sc_checker(struct scene *sc, struct rect r) {
	struct sc_shape *s = sc_add(sc, SC_DRAW, r);

	s->image = SCENE_CHECKER;
	s->scale = SCENE_CHECKER_PX * SCENE_UNIT;
	s->ix = r.x;
	s->iy = r.y;
}

static int sc_floor(int v, int d) {
	return v >= 0 ? v / d : -((-v + d - 1) / d);
}

static int sc_tip_on(const uint8_t *tip, int n, int i, int j) {
	return i >= 0 && j >= 0 && i < n && j < n && tip[j * n + i];
}

static void sc_tip(struct scene *sc, const struct app *a, struct rect box,
                   int ox, int oy) {
	static uint8_t tip[BRUSH_MAX * BRUSH_MAX];
	int tx, ty, n = tool_tip(&a->ed, tip, &tx, &ty), z = a->zoom;
	int px = sc_floor(a->hx - ox, z) - tx, py = sc_floor(a->hy - oy, z) - ty;
	struct sc_color c = sc_tone(TONE_TEXT);

	for (int j = 0; j <= n; j++)
		for (int i = 0, s; i < n; i = s) {
			int k = sc_tip_on(tip, n, i, j) - sc_tip_on(tip, n, i, j - 1);

			for (s = i + 1;
			     s < n &&
			     sc_tip_on(tip, n, s, j) - sc_tip_on(tip, n, s, j - 1) == k;
			     s++)
				;
			if (k)
				sc_fill(sc,
				        sc_clip((struct rect){ox + (px + i) * z,
				                              oy + (py + j) * z - (k < 0),
				                              (s - i) * z, 1},
				                box),
				        c);
		}
	for (int i = 0; i <= n; i++)
		for (int j = 0, s; j < n; j = s) {
			int k = sc_tip_on(tip, n, i, j) - sc_tip_on(tip, n, i - 1, j);

			for (s = j + 1;
			     s < n &&
			     sc_tip_on(tip, n, i, s) - sc_tip_on(tip, n, i - 1, s) == k;
			     s++)
				;
			if (k)
				sc_fill(
				    sc,
				    sc_clip((struct rect){ox + (px + i) * z - (k < 0),
				                          oy + (py + j) * z, 1, (s - j) * z},
				            box),
				    c);
		}
}

static void sc_canvas(struct scene *sc, const struct app *a,
                      const struct item *it) {
	const struct doc *d = a->doc;
	const struct ed *e = &a->ed;
	struct rect box = sc_px(sc, it->r);
	int z = a->zoom, ox = box.x + a->ox, oy = box.y + a->oy;
	struct rect vis = sc_clip((struct rect){ox, oy, d->w * z, d->h * z}, box);
	struct sc_shape *s;

	sc_blank(sc, it->r);
	if (a->set.under == UNDER_TUNDRA)
		sc_fill(sc, vis, sc_argb(sc->stage));
	else if (a->set.under == UNDER_COLOR)
		sc_fill(sc, vis, sc_argb(a->set.under_argb));
	else
		sc_checker(sc, vis);
	if (sc->trace) {
		s = sc_add(sc, SC_DRAW, box);
		s->image = SCENE_TRACE;
		s->scale = z * SCENE_UNIT;
		s->ix = ox;
		s->iy = oy;
		s->fade = 255 - a->trace_alpha;
	}
	s = sc_add(sc, SC_DRAW, box);
	s->image = SCENE_CANVAS;
	s->scale = z * SCENE_UNIT;
	s->ix = ox;
	s->iy = oy;
	if (a->set.grid && z >= 8)
		sc_lines(sc, vis, ox, oy, z, d->w, d->h, sc_tone(TONE_GRID));
	if (e->tilemode)
		sc_lines(sc, vis, ox, oy, 8 * z, (d->w + 7) / 8, (d->h + 7) / 8,
		         sc_tone(TONE_ACCENT));
	if (e->sym & SYM_X)
		sc_fill(sc,
		        sc_clip((struct rect){ox + e->sym_x2 * z / 2, oy, 1, d->h * z},
		                box),
		        sc_tone(TONE_ACCENT));
	if (e->sym & SYM_Y)
		sc_fill(sc,
		        sc_clip((struct rect){ox, oy + e->sym_y2 * z / 2, d->w * z, 1},
		                box),
		        sc_tone(TONE_ACCENT));
	if (d->sel.on)
		sc_outline(sc,
		           (struct rect){ox + d->sel.r.x * z, oy + d->sel.r.y * z,
		                         d->sel.r.w * z, d->sel.r.h * z},
		           box, sc_tone(TONE_ACCENT));
	if (a->visual) {
		struct rect v = app_visual(a);

		sc_outline(sc,
		           (struct rect){ox + v.x * z, oy + v.y * z, v.w * z, v.h * z},
		           box, sc_tone(TONE_FOCUS));
	}
	if (a->cursor)
		sc_outline(
		    sc,
		    (struct rect){ox + a->cx * z - 1, oy + a->cy * z - 1, z + 2, z + 2},
		    box, sc_tone(a->pen ? TONE_ACCENT : TONE_FOCUS));
	sc_layer(sc);
	if (!a->cursor && it->flags & IT_HOT && z > 0)
		sc_tip(sc, a, box, ox, oy);
}

static void sc_preview(struct scene *sc, const struct app *a,
                       const struct item *it) {
	struct sc_shape *s;

	sc_blank(sc, it->r);
	sc_fill(sc, sc_px(sc, it->r), sc_argb(sc->stage));
	s = sc_add(sc, SC_DRAW, sc_px(sc, it->r));
	s->image = SCENE_CANVAS;
	if (a->playing) {
		s->image = SCENE_PREVIEW;
		sc->preview_frame = it->a;
	}
}

static void sc_ref(struct scene *sc, const struct app *a,
                   const struct item *it) {
	struct rect box = sc_px(sc, it->r);
	struct sc_shape *s;
	int z, x, y;

	sc_blank(sc, it->r);
	if (!it->a) {
		if (it->text >= 0)
			sc_center(sc,
			          (struct rect){it->r.x, it->r.y + it->r.h / 2, it->r.w, 1},
			          sc_tx(a, it->text), SC_DIM);
		return;
	}
	sc->ref = app_ref_shown(a);
	app_ref_view(a, sc->ref, box, &z, &x, &y);
	sc_checker(
	    sc,
	    sc_clip((struct rect){x, y, (int)((long)sc->ref->im.w * z / SCENE_UNIT),
	                          (int)((long)sc->ref->im.h * z / SCENE_UNIT)},
	            box));
	s = sc_add(sc, SC_DRAW, box);
	s->image = SCENE_REF;
	s->scale = z;
	s->ix = x;
	s->iy = y;
}

static void sc_item(struct scene *sc, const struct app *a,
                    const struct item *it) {
	struct rect r = it->r;
	int attr = sc_attr(it);

	switch (it->kind) {
	case IT_AREA:
		sc_area(sc, it);
		break;
	case IT_LABEL:
		sc_text(sc, r.x, r.y, r.w, sc_name(a, it),
		        it->flags & IT_ON ? SC_BOLD : 0);
		break;
	case IT_MENU:
	case IT_TAB:
	case IT_PAGE:
	case IT_LAYER:
	case IT_RAMP:
	case IT_WSROW:
		sc_on(sc, it);
		sc_text(sc, r.x + 1, r.y, r.w - 2, sc_name(a, it), attr);
		break;
	case IT_ENTRY:
	case IT_WS:
		sc_hot(sc, it);
		if (it->flags & IT_ON)
			sc_icon(sc, (struct rect){r.x + 1, r.y, 2, 1}, ICON_CHECK,
			        attr ? TONE_DIM : TONE_TEXT);
		if (it->kind == IT_WS) {
			sc_text(sc, r.x + 3, r.y, r.w - 4, it->str, attr);
			break;
		}
		sc_text(sc, r.x + 3, r.y, r.w - 4 - sc_len(it->str), sc_tx(a, it->text),
		        attr);
		sc_right(sc, r, it->str, SC_DIM);
		break;
	case IT_SEP:
		if (r.w > 1)
			sc_fill(sc,
			        (struct rect){r.x * sc->cw + sc->cw / 2,
			                      r.y * sc->ch + sc->ch / 2,
			                      r.w * sc->cw - sc->cw, 1},
			        sc_tone(TONE_BORDER));
		else
			sc_fill(sc,
			        (struct rect){r.x * sc->cw + sc->cw / 2,
			                      r.y * sc->ch + sc->ch / 6, 1,
			                      sc->ch - sc->ch / 3},
			        sc_tone(TONE_BORDER));
		break;
	case IT_BUTTON:
		sc_button(sc, a, it, icon_act(it->act));
		break;
	case IT_TOOL:
		sc_lit(sc, it);
		sc_icon(sc, r, icon_group(it->a), sc_ink(it, 1));
		break;
	case IT_VARIANT:
		sc_button(sc, a, it, icon_act(it->act));
		break;
	case IT_SLIDER:
		sc_slider(sc, a, it);
		break;
	case IT_CHOICE:
		sc_on(sc, it);
		sc_center(sc, r, sc_name(a, it), attr);
		break;
	case IT_CHECK:
		sc_hot(sc, it);
		sc_check(sc, it);
		sc_text(sc, r.x + 2, r.y, r.w - 2, sc_tx(a, it->text), attr);
		break;
	case IT_SWATCH:
		sc_swatch(sc, a, it);
		break;
	case IT_THEME:
		sc_round(sc, sc_inset(sc_px(sc, r), 1), sc_argb(it->argb),
		         sc_tone(TONE_BORDER), sc->ch / 8);
		break;
	case IT_EYE:
		sc_hot(sc, it);
		sc_icon(sc, r, it->flags & IT_ON ? ICON_EYE : ICON_EYE_OFF,
		        it->flags & IT_ON ? TONE_TEXT : TONE_DIM);
		break;
	case IT_LOCK:
		sc_hot(sc, it);
		sc_icon(sc, r, it->flags & IT_ON ? ICON_LOCK : ICON_LOCK_OPEN,
		        it->flags & IT_ON ? TONE_TEXT : TONE_DIM);
		break;
	case IT_ANIM:
		sc_anim(sc, a, it);
		break;
	case IT_FRAME:
		sc_frame(sc, a, it);
		break;
	case IT_CANVAS:
		sc_canvas(sc, a, it);
		break;
	case IT_PREVIEW:
		sc_preview(sc, a, it);
		break;
	case IT_REF:
		sc_ref(sc, a, it);
		break;
	case IT_EDGE:
		sc_fill(sc, sc_inset(sc_px(sc, r), r.w == 1 ? sc->cw / 3 : 0),
		        sc_tone(TONE_ACCENT));
		break;
	case IT_FIELD:
		sc_field(sc, it);
		break;
	case IT_KEYROW:
		sc_on(sc, it);
		sc_text(sc, r.x + 1, r.y, it->b - 2, sc_tx(a, it->text), 0);
		sc_text(sc, r.x + it->b, r.y, r.w - it->b, it->str,
		        it->flags & IT_ON ? SC_BOLD : SC_DIM);
		break;
	case IT_CMD:
		sc_round(sc, sc_inset(sc_px(sc, r), 1),
		         sc_tone(it->flags & IT_HOT ? TONE_RAISED : TONE_BACKGROUND),
		         sc_tone(TONE_BORDER), sc_radius(sc));
		sc_center(sc, r, sc_tx(a, it->text), 0);
		break;
	case IT_DROP:
		sc_box(sc, sc_px(sc, r), sc_tone(TONE_NONE), sc_tone(TONE_ACCENT), 2);
		sc->s[sc->ns - 1].radius = sc_radius(sc);
		break;
	case IT_TEMPLATE:
		sc_template(sc, a, it);
		break;
	}
}

static int sc_starts(const struct item *it, int *edit) {
	if (it->kind == IT_AREA || it->kind == IT_CANVAS)
		return 1;
	if ((it->kind == IT_EDGE || it->kind == IT_DROP) && !*edit) {
		*edit = 1;
		return 1;
	}
	return 0;
}

int scene_build(struct scene *sc, struct app *a) {
	size_t n;
	int edit = 0;

	ui_build(a);
	sc->cols = a->cols;
	sc->rows = a->rows;
	sc->cw = a->cw;
	sc->ch = a->ch;
	sc->ns = sc->nl = sc->dropped = 0;
	sc->canvas_frame = a->doc ? a->ed.frame : -1;
	sc->preview_frame = -1;
	sc->ref = NULL;
	sc->trace = a->trace_px;
	sc->trace_w = a->trace_w;
	sc->trace_h = a->trace_h;
	sc->trace_serial = a->trace_serial;
	sc->checker_w =
	    (sc->cols * sc->cw + SCENE_CHECKER_PX - 1) / SCENE_CHECKER_PX;
	sc->checker_h =
	    (sc->rows * sc->ch + SCENE_CHECKER_PX - 1) / SCENE_CHECKER_PX;
	sc->checker[0] = theme_get(a->theme, "tessel.checker", 0xff3c3c3cu);
	sc->checker[1] = theme_get(a->theme, "tessel.checker2", 0xff4b4b4bu);
	scene_tones(a->theme, sc->tone);
	sc->look = app_look(a);
	sc->stage =
	    0xff000000u | theme_get(a->other ? a->other : a->theme, "background",
	                            sc->tone[TONE_BACKGROUND]);
	n = (size_t)(sc->cols > 0 ? sc->cols : 0) *
	    (size_t)(sc->rows > 0 ? sc->rows : 0);
	if (n > sc->cap_cell) {
		struct sc_cell *c = realloc(sc->cell, n * sizeof(*c));

		if (!c)
			return -1;
		sc->cell = c;
		sc->cap_cell = n;
	}
	for (size_t i = 0; i < n; i++)
		sc->cell[i] = (struct sc_cell){' ', 0};
	for (int i = 0; i < a->nit; i++) {
		if (sc_starts(&a->it[i], &edit))
			sc_layer(sc);
		sc_item(sc, a, &a->it[i]);
	}
	for (int l = 0; l < sc->nl; l++) {
		struct sc_layer *ly = &sc->l[l];
		struct rect b = {0, 0, 0, 0};

		for (int i = ly->first; i < ly->first + ly->n; i++) {
			struct rect r = sc->s[i].r;

			if (!b.w) {
				b = r;
				continue;
			}
			int x1 = b.x + b.w > r.x + r.w ? b.x + b.w : r.x + r.w;
			int y1 = b.y + b.h > r.y + r.h ? b.y + b.h : r.y + r.h;

			b.x = b.x < r.x ? b.x : r.x;
			b.y = b.y < r.y ? b.y : r.y;
			b.w = x1 - b.x;
			b.h = y1 - b.y;
		}
		ly->box = b;
	}
	return 0;
}
