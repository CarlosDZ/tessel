#include <limits.h>
#include <stdlib.h>
#include <string.h>

#include "anim.c"
#include "app.c"
#include "ase.c"
#include "decode.c"
#include "doc.c"
#include "encode.c"
#include "export.c"
#include "gif.c"
#include "icon-art.c"
#include "icons.c"
#include "import.c"
#include "keys.c"
#include "layout.c"
#include "paint.c"
#include "png.c"
#include "project.c"
#include "refs.c"
#include "scene.c"
#include "select.c"
#include "settings.c"
#include "templates.c"
#include "test.h"
#include "text-langs.c"
#include "text.c"
#include "theme.c"
#include "tile.c"
#include "tool.c"
#include "ui.c"
#include "undo.c"
#include "view.c"

#define COLS 200
#define ROWS 56
#define CW 9
#define CH 18

static struct app a;
static struct scene sc;
static struct enc e;
static struct buf b;

static int fr_number(const char *p, size_t n, long *out) {
	size_t i = 0;
	int neg = 0, digits = 0;
	long whole = 0, frac = 0, scale = 1, v;

	if (i < n && p[i] == '-')
		neg = 1, i++;
	for (; i < n && p[i] >= '0' && p[i] <= '9'; i++, digits++)
		if ((whole = whole * 10 + (p[i] - '0')) > 1024)
			return -1;
	if (i < n && p[i] == '.')
		for (i++; i < n && p[i] >= '0' && p[i] <= '9'; i++, digits++)
			if (scale < 100000)
				frac = frac * 10 + (p[i] - '0'), scale *= 10;
	if (i != n || !digits)
		return -1;
	v = whole * 64 + (frac * 64 + scale / 2) / scale;
	if (v > 1024 * 64)
		return -1;
	*out = neg ? -v : v;
	return 0;
}

static int fr_px(long v, int cell) {
	long p = v * cell;

	return (int)(p >= 0 ? (p + 32) / 64 : -((-p + 32) / 64));
}

static const char *apc_next(const char *p, const char *end, const char **body,
                            size_t *len) {
	static const char head[] = "\x1b_frost ";

	for (; p + 8 <= end; p++)
		if (!memcmp(p, head, 8)) {
			const char *q = p + 8;

			while (q + 1 < end && !(q[0] == 0x1b && q[1] == '\\'))
				q++;
			*body = p + 8;
			*len = (size_t)(q - (p + 8));
			return q + 2;
		}
	return NULL;
}

static int count_apc(const char *prefix) {
	const char *p = b.p, *end = b.p + b.n, *body;
	size_t len, k = strlen(prefix);
	int n = 0;

	while ((p = apc_next(p, end, &body, &len)))
		if (len >= k && !memcmp(body, prefix, k))
			n++;
	return n;
}

static const char *find_apc(const char *prefix, size_t *len) {
	const char *p = b.p, *end = b.p + b.n, *body;
	size_t k = strlen(prefix);

	while ((p = apc_next(p, end, &body, len)))
		if (*len >= k && !memcmp(body, prefix, k))
			return body;
	return NULL;
}

static int has(const char *s) {
	size_t k = strlen(s);

	for (size_t i = 0; i + k <= b.n; i++)
		if (!memcmp(b.p + i, s, k))
			return 1;
	return 0;
}

static int tokens(const char *p, size_t n, char tok[][48], int max) {
	int nt = 0;

	for (size_t i = 0; i < n && nt < max;) {
		size_t k = 0;

		while (i < n && p[i] == ' ')
			i++;
		if (i == n)
			break;
		while (i < n && p[i] != ' ' && k < 47)
			tok[nt][k++] = p[i++];
		tok[nt++][k] = 0;
	}
	return nt;
}

static int rect_of(char tok[][48], int at, struct rect *r) {
	long v[4];

	for (int i = 0; i < 4; i++)
		if (fr_number(tok[at + i], strlen(tok[at + i]), &v[i]) < 0)
			return -1;
	r->x = fr_px(v[0], sc.cw);
	r->y = fr_px(v[1], sc.ch);
	r->w = fr_px(v[0] + v[2], sc.cw) - r->x;
	r->h = fr_px(v[1] + v[3], sc.ch) - r->y;
	return 0;
}

static int same_rect(struct rect p, struct rect q) {
	return p.x == q.x && p.y == q.y && p.w == q.w && p.h == q.h;
}

static int layer_exact(int l, int *pool) {
	char head[32], tok[32][48];
	const char *body;
	size_t len;
	int si = 0;

	snprintf(head, sizeof(head), "layer %d below", l + 1);
	if (!(body = find_apc(head, &len)))
		return sc.l[l].n == 0;
	for (size_t i = 0; i < len;) {
		size_t j = i;
		int nt;

		while (j < len && body[j] != ';')
			j++;
		nt = tokens(body + i, j - i, tok, 32);
		i = j + 1;
		if (!nt || !strcmp(tok[0], "layer"))
			continue;
		if (si >= sc.l[l].n)
			return 0;
		{
			const struct sc_shape *s = &sc.s[sc.l[l].first + si++];
			int at = strcmp(tok[0], "draw") ? 1 : 2;
			struct rect r;

			if (nt < at + 4 || rect_of(tok, at, &r) < 0 || !same_rect(r, s->r))
				return 0;
			for (int t = at + 4; s->kind == SC_RECT && t < nt; t++)
				if (tok[t][0] == '#')
					*pool += (int)strlen(tok[t]);
				else if (strcmp(tok[t], "fill") && strcmp(tok[t], "line") &&
				         strcmp(tok[t], "radius") && strcmp(tok[t], "scale") &&
				         strcmp(tok[t], "at") &&
				         (tok[t][0] < '0' || tok[t][0] > '9') &&
				         tok[t][0] != '-')
					*pool += (int)strlen(tok[t]);
			if (s->kind == SC_DRAW && s->scale) {
				long ax, ay, k;

				if (nt != (s->fade > 0 ? 13 : 11) ||
				    fr_number(tok[7], strlen(tok[7]), &k) < 0 ||
				    k != s->scale ||
				    (s->fade > 0 && atoi(tok[12]) != 255 - s->fade) ||
				    fr_number(tok[9], strlen(tok[9]), &ax) < 0 ||
				    fr_number(tok[10], strlen(tok[10]), &ay) < 0 ||
				    r.x + fr_px(ax, sc.cw) != s->ix ||
				    r.y + fr_px(ay, sc.ch) != s->iy)
					return 0;
			}
		}
	}
	return si == sc.l[l].n;
}

static int full_layers(void) {
	int n = 0;

	for (int l = 0; l < sc.nl; l++)
		n += sc.l[l].n > 0;
	return n;
}

static int grid_same(void) {
	for (int i = 0; i < sc.cols * sc.rows; i++)
		if (e.grid[i].cp != sc.cell[i].cp || e.grid[i].attr != sc.cell[i].attr)
			return 0;
	return 1;
}

static void frame(void) {
	b.n = 0;
	b.failed = 0;
	doc_flush(a.doc);
	scene_build(&sc, &a);
	enc_frame(&e, &sc, a.doc, a.other, &b);
}

static const char theme_text[] = "color1 = aa0000\n"
                                 "accent = 3388ff\n"
                                 "background = 0f1417\n"
                                 "surface = 202020\n";

static void test_numbers(void) {
	int bad = 0;

	struct buf t = {NULL, 0, 0, 0};

	for (int cell = 1; cell < 64; cell++)
		for (int px = -1024 * cell; px <= 1024 * cell; px += 1 + cell / 8) {
			long v;

			t.n = 0;
			buf_num(&t, enc_unit(px, cell));
			if (fr_number(t.p + 1, t.n - 1, &v) < 0 || fr_px(v, cell) != px)
				bad++;
		}
	buf_free(&t);
	CHECK(!bad,
	      "every pixel within 1024 cells comes back exact, cells of 1 to 63");
}

static int checker_ok(void) {
	char head[64];
	const char *c, *p = b.p, *end = b.p + b.n, *body;
	size_t len;
	int w = (sc.cols * sc.cw + 7) / 8, h = (sc.rows * sc.ch + 7) / 8, rows = 0;

	snprintf(head, sizeof(head), "image 3 canvas %d %d", w, h);
	if (count_apc(head) != 1 || !(c = find_apc("image 3 colors 1 ", &len)) ||
	    len != 17 + 10 + 9 || memcmp(c + 17, "#3c3c3cff #4b4b4bff", 19))
		return 0;
	while ((p = apc_next(p, end, &body, &len))) {
		int x, y, zw, zh, at;

		if (len < 13 || memcmp(body, "image 3 zone ", 13))
			continue;
		if (sscanf(body, "image 3 zone %d %d %d %d %n", &x, &y, &zw, &zh,
		           &at) != 4 ||
		    x || zw != w || y != rows ||
		    len - (size_t)at != 4 * (((size_t)zw * zh + 2) / 3))
			return 0;
		rows += zh;
	}
	return rows == h;
}

static void test_first(void) {
	int exact = 1, pool = 0;

	frame();
	CHECK(!b.failed && has("\x1b[2J"), "the first frame clears the screen");
	CHECK(count_apc("image 1 canvas 32 32") == 1, "the canvas is made");
	CHECK(count_apc("image 1 colors 1 color0#000000ff color1#aa0000ff") == 1,
	      "with its colours past the transparent one");
	CHECK(count_apc("image 1 zone ") == 0, "a blank drawing sends no pixels");
	CHECK(count_apc("image 2 ") == 0, "the preview image waits for play");
	CHECK(checker_ok(), "the checker is made, coloured and filled");
	CHECK(count_apc("layer ") == full_layers() + 1 && full_layers() > 3,
	      "every layer with shapes is sent, and the background");
	CHECK(count_apc("layer 49 below; rect 0 0 200 56 fill #1c1c1cff") == 1,
	      "the background covers the screen in the grey of tessel");
	for (int l = 0; l < sc.nl; l++)
		exact &= layer_exact(l, &pool);
	CHECK(exact, "every shape lands on its pixels");
	CHECK(pool <= ENC_POOL && sc.ns <= 1024 && sc.nl <= 64,
	      "within the limits of frost");
	CHECK(grid_same(), "the terminal holds the cells of the scene");
}

static void test_still(void) {
	frame();
	CHECK(b.n == 0, "a frame with no change sends nothing");
}

static void test_stroke(void) {
	const char *z;
	size_t len;

	doc_begin(a.doc);
	doc_put(a.doc, a.ed.frame, 0, 5, 7, 1);
	doc_end(a.doc);
	frame();
	CHECK(count_apc("image 1 zone ") == 1, "a stroke sends one zone");
	z = find_apc("image 1 zone ", &len);
	CHECK(z && len > 21 && !memcmp(z, "image 1 zone 5 7 1 1 ", 21),
	      "the zone is the pixel");
	CHECK(count_apc("image 1 canvas") == 0, "the canvas stays");
	CHECK(!has("\x1b[2J"), "the screen is not cleared");
	CHECK(count_apc("layer ") < sc.nl, "most layers stay");
}

static void test_resize(void) {
	app_resize(&a, COLS - 20, ROWS, CW, CH);
	enc_reset(&e);
	frame();
	CHECK(has("\x1b[2J") && count_apc("layer ") == full_layers() + 1,
	      "a resize sends the whole screen again");
	CHECK(checker_ok(), "and a checker of its size");
	CHECK(count_apc("image 1 canvas") == 0, "but not the canvas");
	app_resize(&a, COLS, ROWS, CW, CH);
	enc_reset(&e);
	frame();
}

static void test_cycle(void) {
	struct doc_ramp warm = {"Warm", 3, {1, 2, 3}};
	int ai = a.doc->nanims, colors = 0, zones = 0, made = 0;
	char last[64] = "";

	doc_ramp_set(a.doc, 0, &warm);
	CHECK(doc_anim_cycle(a.doc, 0, 1, 100, "cycle") == 0, "a colour cycle");
	a.ed.frame = a.doc->anims[ai].first;
	app_tick(&a, 1000);
	frame();
	CHECK(count_apc("image 2 ") == 0, "the preview waits while still");
	app_act(&a, ACT_PLAY, 1);
	for (int t = 0; t < 3; t++) {
		const char *c;
		size_t len;

		app_tick(&a, 1000 + (uint64_t)t * 100 + 1);
		frame();
		made += count_apc("image 2 canvas");
		zones += count_apc("image 2 zone");
		if ((c = find_apc("image 2 colors", &len)) &&
		    strncmp(last, c, len < 63 ? len : 63)) {
			colors++;
			snprintf(last, sizeof(last), "%.*s", (int)(len < 63 ? len : 63), c);
		}
	}
	CHECK(made == 1, "the preview image is made once");
	CHECK(zones == 1, "its pixels go once");
	CHECK(colors == 3, "each frame of the cycle changes its colours");
	app_act(&a, ACT_PLAY, 1);
	app_tick(&a, 2000);
	frame();
	CHECK(count_apc("image 2 ") == 0, "a stop leaves the preview alone");
}

static void mk(struct scene *s) {
	memset(s, 0, sizeof(*s));
	s->cols = 20;
	s->rows = 10;
	s->cw = 8;
	s->ch = 16;
	s->cap_cell = 200;
	s->cell = calloc(200, sizeof(*s->cell));
	for (int i = 0; i < 200; i++)
		s->cell[i] = (struct sc_cell){' ', 0};
	s->canvas_frame = s->preview_frame = -1;
}

static void put_layer(struct scene *s, struct rect r, uint32_t argb) {
	struct sc_shape *sh = &s->s[s->ns];

	memset(sh, 0, sizeof(*sh));
	sh->kind = SC_RECT;
	sh->r = r;
	sh->fill = (struct sc_color){TONE_ARGB, argb};
	s->l[s->nl++] = (struct sc_layer){s->ns++, 1, r};
}

static void test_restack(void) {
	struct scene m;
	struct enc x;

	mk(&m);
	enc_init(&x);
	put_layer(&m, (struct rect){0, 0, 40, 40}, 0xff0000ff);
	put_layer(&m, (struct rect){100, 0, 20, 20}, 0xff00ff00);
	put_layer(&m, (struct rect){20, 20, 40, 40}, 0xffff0000);
	b.n = 0;
	enc_frame(&x, &m, NULL, NULL, &b);
	CHECK(count_apc("layer ") == 4, "three layers and the background");
	m.s[0].fill.argb = 0xff000080;
	b.n = 0;
	enc_frame(&x, &m, NULL, NULL, &b);
	CHECK(count_apc("layer 1 ") == 1 && count_apc("layer 3 ") == 1 &&
	          count_apc("layer 2 ") == 0,
	      "a changed layer goes again with the later ones it touches");
	m.nl = 2;
	b.n = 0;
	enc_frame(&x, &m, NULL, NULL, &b);
	CHECK(count_apc("delete 3") == 1 && count_apc("layer ") == 0,
	      "a layer that is gone is deleted");
	m.cell[21] = (struct sc_cell){0xf0208, SC_BOLD};
	b.n = 0;
	enc_frame(&x, &m, NULL, NULL, &b);
	CHECK(b.n == strlen("\x1b[2;2H\x1b[0m\x1b[1m\x1b[38;2;0;0;0m"
	                    "\xf3\xb0\x88\x88") &&
	          has("\x1b[2;2H\x1b[0m\x1b[1m\x1b[38;2;0;0;0m\xf3\xb0\x88\x88"),
	      "one cell, bold, in its colour, in utf-8");
	m.s[0].radius = m.cw;
	b.n = 0;
	enc_frame(&x, &m, NULL, NULL, &b);
	CHECK(count_apc("layer 1 ") == 1 && has(" radius 1 fill #"),
	      "a rounded corner goes in cells");
	enc_free(&x);
	free(m.cell);
}

static void test_pool(void) {
	struct scene m;
	struct enc x;
	int total = 0;

	mk(&m);
	enc_init(&x);
	for (int l = 0; l < 4; l++) {
		m.l[m.nl] = (struct sc_layer){m.ns, 0, {0, 0, 160, 160}};
		for (int i = 0; i < 240; i++) {
			struct sc_shape *sh = &m.s[m.ns++];

			memset(sh, 0, sizeof(*sh));
			sh->kind = SC_RECT;
			sh->r = (struct rect){i % 16, i / 16, 1, 1};
			sh->fill = (struct sc_color){TONE_ARGB, 0xff000000u | (uint32_t)i};
			sh->line = (struct sc_color){TONE_BACKGROUND, 0};
			sh->line_px = 1;
			m.l[m.nl].n++;
		}
		m.nl++;
	}
	b.n = 0;
	enc_frame(&x, &m, NULL, NULL, &b);
	for (int l = 0; l < SCENE_LAYERS; l++)
		total += x.pool[l];
	CHECK(total <= ENC_POOL && total > ENC_POOL - 20,
	      "the colour names stop at the pool frost has");
	enc_free(&x);
	free(m.cell);
}

static size_t gather(int img, uint8_t *out, size_t cap) {
	static const char abc[] =
	    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	const char *p = b.p, *end = b.p + b.n, *body;
	char head[32];
	size_t len, n = 0, k;
	uint32_t v = 0;
	int bits = 0;

	k = (size_t)snprintf(head, sizeof(head), "image %d ", img);
	while ((p = apc_next(p, end, &body, &len))) {
		const char *q;

		if (len < k + 5 || memcmp(body, head, k) ||
		    (memcmp(body + k, "part ", 5) && memcmp(body + k, "data ", 5)))
			continue;
		for (q = body + k + 5; q < body + len && *q != '='; q++) {
			const char *at = strchr(abc, *q);

			if (!at || !*q)
				return 0;
			v = v << 6 | (uint32_t)(at - abc);
			if ((bits += 6) >= 8 && n < cap)
				out[n++] = (uint8_t)(v >> (bits -= 8));
		}
	}
	return n;
}

static void test_refs(void) {
	uint32_t *px = malloc(200 * 200 * sizeof(*px)), seed = 7;
	uint8_t *got = malloc(1 << 20);
	char err[DOC_ERR];
	struct png p;
	void *png = NULL;
	size_t len = 0, n;
	int exact = 1, pool = 0;
	struct image im = {0};

	for (int i = 0; i < 200 * 200; i++)
		px[i] = 0xff000000u | (seed = seed * 1103515245u + 12345u) >> 8;
	if (png_begin(&p, 200, 200, NULL, 0, 0, 0) < 0 ||
	    png_frame(&p, NULL, px, 0) < 0 || png_end(&p, &png, &len) < 0)
		abort();
	png_free(&p);
	app_ref_add(&a, "/r/noise.png", png, len, err);
	ui_build(&a);
	for (int i = 0; i < a.nit; i++)
		if (a.it[i].kind == IT_TAB &&
		    a.set.w[a.set.ws].lay.g[a.it[i].a].tabs[a.it[i].b] == PANEL_REFS) {
			struct pev ev;

			memset(&ev, 0, sizeof(ev));
			ev.x = a.it[i].r.x * CW;
			ev.y = a.it[i].r.y * CH;
			app_pointer(&a, &ev);
			ev.kind = PEV_UP;
			app_pointer(&a, &ev);
			break;
		}
	frame();
	n = gather(SCENE_REF, got, 1 << 20);
	CHECK(len > ENC_PART && count_apc("image 4 part ") == 1 &&
	          count_apc("image 4 data ") == 1 && n == len &&
	          !memcmp(got, png, len),
	      "a reference goes to frost as its own file, in parts");
	CHECK(has("; draw 4 "), "and is drawn in its panel");
	frame();
	CHECK(count_apc("image 4 ") == 0, "it is sent once");
	app_act(&a, ACT_TRACE, 1);
	frame();
	n = gather(SCENE_TRACE, got, 1 << 20);
	CHECK(count_apc("image 5 data ") == 1 &&
	          decode_image(got, n, &im, err) == 0 && im.w == 32 && im.h == 32,
	      "the trace goes as a png the size of the drawing");
	CHECK(has("; draw 5 ") && has(" alpha 128"),
	      "drawn under the canvas, half seen");
	for (int l = 0; l < sc.nl; l++)
		exact &= layer_exact(l, &pool);
	CHECK(exact, "every shape still lands on its pixels");
	image_free(&im);
	free(png);
	free(got);
	free(px);
}

static void test_stop(void) {
	b.n = 0;
	enc_stop(&b);
	CHECK(count_apc("image 1 drop") == 1 && count_apc("image 2 drop") == 1 &&
	          count_apc("image 4 drop") == 1 &&
	          count_apc("image 5 drop") == 1 && count_apc("clear") == 1 &&
	          has("\x1b[?1049l") && has("\x1b[<u"),
	      "leaving drops the images and the layers and gives the screen back");
	b.n = 0;
	enc_start(&b);
	CHECK(has("\x1b[?1016h") && has("\x1b[>1u") && has("\x1b[?2004h"),
	      "starting asks for pixels, kitty keys and pastes");
}

static void test_look(void) {
	const struct item *it = NULL;

	frame();
	for (int i = 0; i < a.nit; i++)
		if (a.it[i].kind == IT_CANVAS)
			it = &a.it[i];
	a.hover = 1;
	a.hx = (it->r.x + it->r.w / 2) * a.cw;
	a.hy = (it->r.y + it->r.h / 2) * a.ch;
	frame();
	CHECK(sc.look == LOOK_CROSS && has("\x1b]22;crosshair\x1b\\"),
	      "over the canvas the pointer is a cross");
	CHECK(count_apc("layer ") == 1 && count_apc("delete ") == 0,
	      "and only the outline of the brush goes out");
	frame();
	CHECK(!has("\x1b]22;"), "said once");
	a.hover = 0;
	frame();
	CHECK(has("\x1b]22;default\x1b\\"), "away from it, the arrow again");
	CHECK(count_apc("layer ") == 0 && count_apc("delete ") == 1,
	      "and only the outline goes away");
	b.n = 0;
	enc_stop(&b);
	CHECK(has("\x1b]22;default\x1b\\"), "and on leaving");
}

static void test_icons(void) {
	static struct icons ic;
	char head[64];
	int px = icons_px(CH);

	CHECK(icons_init(&ic) == 0, "the icons are made");
	sc.icons = &ic;
	enc_reset(&e);
	frame();
	snprintf(head, sizeof(head), "image 6 canvas %d %d", ENC_ICON_COLS * px,
	         (ICON_COUNT + ENC_ICON_COLS - 1) / ENC_ICON_COLS * px);
	CHECK(count_apc(head) == 1 && count_apc("image 7 canvas ") == 1 &&
	          count_apc("image 8 canvas ") == 1 &&
	          count_apc("image 6 zone ") > 0 &&
	          count_apc("image 7 colors 1 #8c8c8cff") == 1,
	      "an atlas of icons goes up for each tone, in its colour");
	CHECK(has("; draw 6 ") && has(" scale 1 at "),
	      "and the icons are drawn from it at their size");
	frame();
	CHECK(count_apc("image 6 ") == 0, "it goes up once");
	sc.icons = NULL;
	e.icons = NULL;
	e.icon_px = 0;
}

int main(void) {
	struct theme *th = theme_new();

	theme_parse(th, theme_text, sizeof(theme_text) - 1);
	app_init(&a, NULL, 0);
	app_theme(&a, th);
	app_resize(&a, COLS, ROWS, CW, CH);
	app_new_doc(&a, 32, 32);
	scene_init(&sc);
	enc_init(&e);
	test_numbers();
	test_first();
	test_still();
	test_stroke();
	test_resize();
	test_cycle();
	test_restack();
	test_pool();
	test_refs();
	test_icons();
	test_look();
	test_stop();
	enc_free(&e);
	scene_free(&sc);
	buf_free(&b);
	app_free(&a);
	free(th);
	return test_summary();
}
