#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <tundra/conf.h>

#include "layout.h"

static const int layout_panel_texts[PANEL_COUNT] = {
    TEXT_PANEL_TOOLS,  TEXT_PANEL_VARIANTS, TEXT_PANEL_PROPS,
    TEXT_PANEL_COLOR,  TEXT_PANEL_PALETTE,  TEXT_PANEL_PREVIEW,
    TEXT_PANEL_LAYERS, TEXT_PANEL_ANIMS,    TEXT_PANEL_TIMELINE,
    TEXT_PANEL_REFS,
};

static const char *const layout_docks[] = {"left", "right", "bottom", "float"};

static const int layout_bar_draw[] = {
    ACT_NEW,       ACT_OPEN,     ACT_SAVE,    LAYOUT_SEP,     ACT_UNDO,
    ACT_REDO,      LAYOUT_SEP,   ACT_CUT,     ACT_COPY,       ACT_PASTE,
    LAYOUT_SEP,    ACT_FLIP_H,   ACT_FLIP_V,  ACT_ROTATE_CCW, ACT_ROTATE_CW,
    LAYOUT_SEP,    ACT_ZOOM_OUT, ACT_ZOOM_IN, ACT_ZOOM_FIT,   LAYOUT_SEP,
    ACT_TILE_MODE, ACT_GRID,     LAYOUT_SEP,  ACT_PLAY,
};

const char *layout_panel_name(int panel) {
	return text_keys[layout_panel_texts[panel]] + strlen("panel.");
}

static void layout_group(struct layout *l, int dock, int size, int a, int b) {
	struct group *g = &l->g[l->ngroups++];

	memset(g, 0, sizeof(*g));
	g->dock = dock;
	g->size = size;
	g->tabs[g->ntabs++] = a;
	if (b >= 0)
		g->tabs[g->ntabs++] = b;
}

static void layout_bar(struct layout *l) {
	l->nbar = (int)(sizeof(layout_bar_draw) / sizeof(layout_bar_draw[0]));
	memcpy(l->bar, layout_bar_draw, sizeof(layout_bar_draw));
}

void layout_draw(struct layout *l) {
	memset(l, 0, sizeof(*l));
	l->left = 26;
	l->right = 28;
	l->bottom = 7;
	layout_group(l, DOCK_LEFT, 3, PANEL_TOOLS, -1);
	layout_group(l, DOCK_LEFT, 6, PANEL_VARIANTS, -1);
	layout_group(l, DOCK_LEFT, 11, PANEL_PROPS, -1);
	layout_group(l, DOCK_LEFT, 12, PANEL_COLOR, -1);
	layout_group(l, DOCK_LEFT, 0, PANEL_PALETTE, -1);
	layout_group(l, DOCK_RIGHT, 12, PANEL_PREVIEW, PANEL_REFS);
	layout_group(l, DOCK_RIGHT, 12, PANEL_LAYERS, -1);
	layout_group(l, DOCK_RIGHT, 0, PANEL_ANIMS, -1);
	layout_group(l, DOCK_BOTTOM, 0, PANEL_TIMELINE, -1);
	layout_bar(l);
}

void layout_animate(struct layout *l) {
	memset(l, 0, sizeof(*l));
	l->left = 26;
	l->right = 32;
	l->bottom = 12;
	layout_group(l, DOCK_LEFT, 3, PANEL_TOOLS, -1);
	layout_group(l, DOCK_LEFT, 6, PANEL_VARIANTS, -1);
	layout_group(l, DOCK_LEFT, 11, PANEL_PROPS, -1);
	layout_group(l, DOCK_LEFT, 0, PANEL_COLOR, PANEL_PALETTE);
	layout_group(l, DOCK_RIGHT, 16, PANEL_PREVIEW, PANEL_REFS);
	layout_group(l, DOCK_RIGHT, 0, PANEL_ANIMS, PANEL_LAYERS);
	layout_group(l, DOCK_BOTTOM, 0, PANEL_TIMELINE, -1);
	layout_bar(l);
}

int layout_panel(const struct layout *l, int panel, int *tab) {
	for (int g = 0; g < l->ngroups; g++)
		for (int t = 0; t < l->g[g].ntabs; t++)
			if (l->g[g].tabs[t] == panel) {
				if (tab)
					*tab = t;
				return g;
			}
	return -1;
}

int layout_ok(struct layout *l) {
	int seen[PANEL_COUNT] = {0};

	if (l->left < 0 || l->right < 0 || l->bottom < 0 || l->left > 999 ||
	    l->right > 999 || l->bottom > 999 || l->ngroups > PANEL_COUNT ||
	    l->nbar > LAYOUT_BAR_MAX)
		return -2;
	for (int i = 0; i < l->nbar; i++)
		if (l->bar[i] < 0 || l->bar[i] > LAYOUT_SEP)
			return -2;
	for (int g = 0; g < l->ngroups; g++) {
		const struct group *gr = &l->g[g];

		if (gr->dock < DOCK_LEFT || gr->dock > DOCK_FLOAT || gr->ntabs < 1 ||
		    gr->ntabs > PANEL_COUNT || gr->active < 0 ||
		    gr->active >= gr->ntabs || gr->size < 0 || gr->size > 999)
			return -2;
		for (int t = 0; t < gr->ntabs; t++) {
			if (gr->tabs[t] < 0 || gr->tabs[t] >= PANEL_COUNT ||
			    seen[gr->tabs[t]]++)
				return -2;
		}
	}
	for (int p = 0; p < PANEL_COUNT; p++) {
		int g = l->ngroups - 1;

		while (g >= 0 && l->g[g].dock != DOCK_RIGHT)
			g--;
		if (seen[p])
			continue;
		if (g < 0)
			layout_group(l, DOCK_RIGHT, 0, p, -1);
		else
			l->g[g].tabs[l->g[g].ntabs++] = p;
	}
	return 0;
}

static int layout_clamp(int v, int lo, int hi) {
	return v < lo ? lo : v > hi ? hi : v;
}

static void layout_stack(const struct layout *l, struct place *p, int dock) {
	struct rect r = p->dock[dock];
	int n = 0, k = 0, pos = dock == DOCK_BOTTOM ? r.x : r.y;
	int end = dock == DOCK_BOTTOM ? r.x + r.w : r.y + r.h;
	int min = dock == DOCK_BOTTOM ? 6 : 2;

	for (int g = 0; g < l->ngroups; g++)
		n += l->g[g].dock == dock;
	for (int g = 0; g < l->ngroups; g++) {
		int size, room;

		if (l->g[g].dock != dock)
			continue;
		room = end - pos - min * (n - 1 - k);
		size = k == n - 1
		           ? end - pos
		           : layout_clamp(l->g[g].size, min, room < min ? min : room);
		if (size > end - pos)
			size = end - pos;
		if (size < 0)
			size = 0;
		p->group[g] = dock == DOCK_BOTTOM ? (struct rect){pos, r.y, size, r.h}
		                                  : (struct rect){r.x, pos, r.w, size};
		pos += size;
		k++;
	}
}

void layout_place(const struct layout *l, int cols, int rows, struct place *p) {
	int has[3] = {0}, lw, rw, bh, top = 2, h = rows - 3, side;

	memset(p, 0, sizeof(*p));
	p->cols = cols;
	p->rows = rows;
	if (h < 1)
		h = 0;
	for (int g = 0; g < l->ngroups; g++)
		if (l->g[g].dock != DOCK_FLOAT)
			has[l->g[g].dock] = 1;
	p->menu = (struct rect){0, 0, cols, rows > 0};
	p->bar = (struct rect){0, 1, cols, rows > 1};
	p->status = (struct rect){0, rows - 1, cols, rows > 2};
	side = cols - LAYOUT_MIN_W < 0 ? 0 : (cols - LAYOUT_MIN_W) / 2;
	lw = has[DOCK_LEFT] ? layout_clamp(l->left, 8, 999) : 0;
	rw = has[DOCK_RIGHT] ? layout_clamp(l->right, 8, 999) : 0;
	lw = lw > side ? side : lw;
	rw = rw > side ? side : rw;
	bh = has[DOCK_BOTTOM] ? layout_clamp(l->bottom, 3, 999) : 0;
	bh = bh > h - LAYOUT_MIN_H ? (h - LAYOUT_MIN_H < 0 ? 0 : h - LAYOUT_MIN_H)
	                           : bh;
	p->dock[DOCK_LEFT] = (struct rect){0, top, lw, h};
	p->dock[DOCK_RIGHT] = (struct rect){cols - rw, top, rw, h};
	p->dock[DOCK_BOTTOM] = (struct rect){lw, top + h - bh, cols - lw - rw, bh};
	p->canvas = (struct rect){lw, top, cols - lw - rw, h - bh};
	for (int d = DOCK_LEFT; d <= DOCK_BOTTOM; d++)
		layout_stack(l, p, d);
	for (int g = 0; g < l->ngroups; g++) {
		const struct group *gr = &l->g[g];
		int w, gh;

		if (gr->dock != DOCK_FLOAT)
			continue;
		w = layout_clamp(gr->w, 8, cols < 8 ? 8 : cols);
		gh = layout_clamp(gr->h, 3, h < 3 ? 3 : h);
		p->group[g] =
		    (struct rect){layout_clamp(gr->x, 0, cols - w),
		                  layout_clamp(gr->y, top, top + h - gh), w, gh};
	}
}

struct rect layout_body(const struct place *p, int g) {
	struct rect r = p->group[g];

	if (r.h < 1 || r.w < 3)
		return (struct rect){r.x, r.y, 0, 0};
	return (struct rect){r.x + 1, r.y + 1, r.w - 2, r.h - 1};
}

static int layout_in(struct rect r, int x, int y) {
	return x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h;
}

static int layout_order(const struct layout *l, int g) {
	int k = 0;

	for (int i = 0; i < g; i++)
		k += l->g[i].dock == l->g[g].dock;
	return k;
}

static int layout_hit(const struct layout *l, const struct place *p, int x,
                      int y) {
	for (int g = l->ngroups - 1; g >= 0; g--)
		if (l->g[g].dock == DOCK_FLOAT && layout_in(p->group[g], x, y))
			return g;
	for (int g = 0; g < l->ngroups; g++)
		if (l->g[g].dock != DOCK_FLOAT && layout_in(p->group[g], x, y))
			return g;
	return -1;
}

int layout_drop_at(const struct layout *l, const struct place *p, int panel,
                   int x, int y, struct drop *d) {
	int g = layout_hit(l, p, x, y), own = layout_panel(l, panel, NULL);
	struct rect c = p->canvas;

	memset(d, 0, sizeof(*d));
	if (g >= 0) {
		struct rect r = p->group[g];
		const struct group *gr = &l->g[g];

		if (y == r.y || gr->dock == DOCK_FLOAT) {
			d->kind = DROP_TAB;
			d->group = g;
		} else {
			int after = gr->dock == DOCK_BOTTOM ? x >= r.x + r.w / 2
			                                    : y >= r.y + 1 + (r.h - 1) / 2;

			d->kind = DROP_DOCK;
			d->dock = gr->dock;
			d->at = layout_order(l, g) + after;
		}
	} else if (layout_in(c, x, y)) {
		d->kind = DROP_DOCK;
		d->at = -1;
		if (x < c.x + 3)
			d->dock = DOCK_LEFT;
		else if (x >= c.x + c.w - 3)
			d->dock = DOCK_RIGHT;
		else if (y >= c.y + c.h - 2)
			d->dock = DOCK_BOTTOM;
		else {
			d->kind = DROP_FLOAT;
			d->x = x < LAYOUT_FLOAT_W / 2 ? 0 : x - LAYOUT_FLOAT_W / 2;
			d->y = y;
		}
	} else {
		return d->kind = DROP_NONE;
	}
	if (d->kind == DROP_TAB && d->group == own)
		d->kind = DROP_NONE;
	return d->kind;
}

static void layout_take(struct layout *l, int g, int t) {
	struct group *gr = &l->g[g];

	if (gr->ntabs == 1) {
		memmove(l->g + g, l->g + g + 1,
		        (size_t)(l->ngroups - g - 1) * sizeof(*l->g));
		memset(&l->g[--l->ngroups], 0, sizeof(*l->g));
		return;
	}
	memmove(gr->tabs + t, gr->tabs + t + 1,
	        (size_t)(gr->ntabs - t - 1) * sizeof(*gr->tabs));
	gr->tabs[--gr->ntabs] = 0;
	if (gr->active > t || gr->active == gr->ntabs)
		gr->active--;
}

static int layout_nth(const struct layout *l, int dock, int at) {
	int k = 0, last = -1;

	for (int g = 0; g < l->ngroups; g++) {
		if (l->g[g].dock != dock)
			continue;
		if (k++ == at)
			return g;
		last = g;
	}
	return last < 0 ? l->ngroups : last + 1;
}

int layout_move(struct layout *l, int panel, const struct drop *d) {
	int t, g = layout_panel(l, panel, &t), gone, ref = -1;
	struct group old, *ng;

	if (g < 0 || d->kind == DROP_NONE ||
	    (d->kind == DROP_TAB && (d->group < 0 || d->group >= l->ngroups)))
		return -2;
	if (d->kind == DROP_TAB && d->group == g)
		return 0;
	old = l->g[g];
	gone = old.ntabs == 1;
	if (d->kind == DROP_DOCK)
		ref = layout_nth(l, d->dock, d->at < 0 ? PANEL_COUNT : d->at);
	layout_take(l, g, t);
	if (d->kind == DROP_TAB) {
		struct group *to =
		    &l->g[gone && d->group > g ? d->group - 1 : d->group];

		to->tabs[to->ntabs] = panel;
		to->active = to->ntabs++;
		return 0;
	}
	if (gone && ref > g)
		ref--;
	if (d->kind == DROP_FLOAT)
		ref = l->ngroups;
	memmove(l->g + ref + 1, l->g + ref,
	        (size_t)(l->ngroups - ref) * sizeof(*l->g));
	l->ngroups++;
	ng = &l->g[ref];
	memset(ng, 0, sizeof(*ng));
	ng->tabs[ng->ntabs++] = panel;
	if (d->kind == DROP_DOCK) {
		ng->dock = d->dock;
		ng->size = d->dock == DOCK_BOTTOM ? 30 : 8;
	} else {
		ng->dock = DOCK_FLOAT;
		ng->x = d->x;
		ng->y = d->y;
		ng->w = gone && old.dock == DOCK_FLOAT ? old.w : LAYOUT_FLOAT_W;
		ng->h = gone && old.dock == DOCK_FLOAT ? old.h : LAYOUT_FLOAT_H;
	}
	return 0;
}

int layout_resize(struct layout *l, const struct place *p, int edge, int x,
                  int y) {
	int g = edge >= EDGE_CORNER ? edge - EDGE_CORNER : edge - EDGE_GROUP;

	if (edge >= EDGE_GROUP && (g >= l->ngroups || g >= PANEL_COUNT))
		return -2;
	if (edge == EDGE_LEFT)
		l->left = layout_clamp(x, 8, 999);
	else if (edge == EDGE_RIGHT)
		l->right = layout_clamp(p->cols - 1 - x, 8, 999);
	else if (edge == EDGE_BOTTOM)
		l->bottom = layout_clamp(p->rows - 2 - y, 3, 999);
	else if (edge >= EDGE_GROUP && edge < EDGE_CORNER &&
	         l->g[g].dock != DOCK_FLOAT)
		l->g[g].size =
		    layout_clamp(l->g[g].dock == DOCK_BOTTOM ? x - p->group[g].x + 1
		                                             : y - p->group[g].y + 1,
		                 2, 999);
	else if (edge >= EDGE_CORNER && l->g[g].dock == DOCK_FLOAT) {
		l->g[g].x = p->group[g].x;
		l->g[g].y = p->group[g].y;
		l->g[g].w = layout_clamp(x - p->group[g].x + 1, 8, 999);
		l->g[g].h = layout_clamp(y - p->group[g].y + 1, 3, 999);
	} else
		return -2;
	return 0;
}

int layout_bar_toggle(struct layout *l, int act) {
	if (act < 0 || act > LAYOUT_SEP)
		return -2;
	for (int i = 0; act != LAYOUT_SEP && i < l->nbar; i++)
		if (l->bar[i] == act) {
			memmove(l->bar + i, l->bar + i + 1,
			        (size_t)(l->nbar - i - 1) * sizeof(*l->bar));
			l->bar[--l->nbar] = 0;
			return 0;
		}
	if (l->nbar == LAYOUT_BAR_MAX)
		return -2;
	l->bar[l->nbar++] = act;
	return 0;
}

int layout_bar_remove(struct layout *l, int i) {
	if (i < 0 || i >= l->nbar)
		return -2;
	memmove(l->bar + i, l->bar + i + 1,
	        (size_t)(l->nbar - i - 1) * sizeof(*l->bar));
	l->bar[--l->nbar] = 0;
	return 0;
}

static const char *layout_act_name(int act) {
	return act == LAYOUT_SEP ? "-" : text_keys[act_texts[act]] + strlen("act.");
}

static void layout_put(char *out, size_t n, size_t *k, const char *s) {
	for (; *s; s++, (*k)++)
		if (*k + 1 < n)
			out[*k] = *s;
}

static void layout_key(char *out, size_t n, size_t *k, const char *key) {
	layout_put(out, n, k, "\t");
	layout_put(out, n, k, key);
	layout_put(out, n, k, " = ");
}

static void layout_int(char *out, size_t n, size_t *k, int v) {
	char buf[16];

	snprintf(buf, sizeof(buf), "%d", v);
	layout_put(out, n, k, buf);
}

size_t layout_write(const struct layout *l, char *out, size_t n) {
	static const char *const keys[] = {"left", "right", "bottom"};
	const int sizes[] = {l->left, l->right, l->bottom};
	size_t k = 0;

	for (int i = 0; i < 3; i++) {
		layout_key(out, n, &k, keys[i]);
		layout_int(out, n, &k, sizes[i]);
		layout_put(out, n, &k, "\n");
	}
	for (int i = 0; i < l->nbar;) {
		size_t len = 0;

		layout_key(out, n, &k, "bar");
		layout_put(out, n, &k, "\"");
		for (; i < l->nbar && len < 160; i++) {
			const char *name = layout_act_name(l->bar[i]);

			if (len)
				layout_put(out, n, &k, " ");
			layout_put(out, n, &k, name);
			len += strlen(name) + 1;
		}
		layout_put(out, n, &k, "\"\n");
	}
	for (int g = 0; g < l->ngroups; g++) {
		const struct group *gr = &l->g[g];
		const int floating[] = {gr->x, gr->y, gr->w, gr->h, gr->active};
		const int docked[] = {gr->size, gr->active};
		const int *nums = gr->dock == DOCK_FLOAT ? floating : docked;
		int nnums = gr->dock == DOCK_FLOAT ? 5 : 2;

		layout_key(out, n, &k, "group");
		layout_put(out, n, &k, "\"");
		layout_put(out, n, &k, layout_docks[gr->dock]);
		for (int i = 0; i < nnums; i++) {
			layout_put(out, n, &k, " ");
			layout_int(out, n, &k, nums[i]);
		}
		for (int t = 0; t < gr->ntabs; t++) {
			layout_put(out, n, &k, " ");
			layout_put(out, n, &k, layout_panel_name(gr->tabs[t]));
		}
		layout_put(out, n, &k, "\"\n");
	}
	if (n)
		out[k < n ? k : n - 1] = 0;
	return k;
}

static int layout_num(const char **p, int *v) {
	char *end;
	long x;

	while (**p == ' ')
		(*p)++;
	if (**p < '0' || **p > '9')
		return -2;
	x = strtol(*p, &end, 10);
	if (x > 999 || (*end && *end != ' '))
		return -2;
	*v = (int)x;
	*p = end;
	return 0;
}

static int layout_word(const char **p, char *w, size_t n) {
	size_t k = 0;

	while (**p == ' ')
		(*p)++;
	while (**p && **p != ' ') {
		if (k + 1 == n)
			return -2;
		w[k++] = *(*p)++;
	}
	w[k] = 0;
	return k ? 0 : -1;
}

static int layout_find(const char *w, int kind) {
	int n = kind ? PANEL_COUNT : ACT_COUNT;

	if (!kind && !strcmp(w, "-"))
		return LAYOUT_SEP;
	for (int i = 0; i < n; i++)
		if (!strcmp(w, kind ? layout_panel_name(i) : layout_act_name(i)))
			return i;
	return -1;
}

static int layout_read_group(struct layout *l, const char *v) {
	struct group g = {0};
	char w[TCONF_NAME_MAX];
	int d, rc;

	if (l->ngroups == PANEL_COUNT || layout_word(&v, w, sizeof(w)) < 0)
		return -2;
	for (d = 0; d < 4 && strcmp(w, layout_docks[d]); d++)
		;
	if (d == 4)
		return -2;
	g.dock = d;
	if (d == DOCK_FLOAT ? layout_num(&v, &g.x) || layout_num(&v, &g.y) ||
	                          layout_num(&v, &g.w) || layout_num(&v, &g.h)
	                    : layout_num(&v, &g.size))
		return -2;
	if (layout_num(&v, &g.active))
		return -2;
	while ((rc = layout_word(&v, w, sizeof(w))) == 0) {
		int p = layout_find(w, 1);

		if (p < 0 || g.ntabs == PANEL_COUNT)
			return -2;
		g.tabs[g.ntabs++] = p;
	}
	if (rc < -1 || !g.ntabs)
		return -2;
	l->g[l->ngroups++] = g;
	return 0;
}

int layout_read(struct layout *l, const char *key, const char *value) {
	const char *v = value;
	char w[TCONF_NAME_MAX];
	int rc;

	if (!strcmp(key, "left"))
		return layout_num(&v, &l->left) || *v ? -2 : 0;
	if (!strcmp(key, "right"))
		return layout_num(&v, &l->right) || *v ? -2 : 0;
	if (!strcmp(key, "bottom"))
		return layout_num(&v, &l->bottom) || *v ? -2 : 0;
	if (!strcmp(key, "group"))
		return layout_read_group(l, value);
	if (strcmp(key, "bar"))
		return -2;
	while ((rc = layout_word(&v, w, sizeof(w))) == 0) {
		int a = layout_find(w, 0);

		if (a < 0 || l->nbar == LAYOUT_BAR_MAX)
			return -2;
		l->bar[l->nbar++] = a;
	}
	return rc < -1 ? -2 : 0;
}
