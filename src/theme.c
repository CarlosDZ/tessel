#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "theme.h"

struct theme *theme_new(void) { return calloc(1, sizeof(struct theme)); }

static int theme_hex(char c) {
	if (c >= '0' && c <= '9')
		return c - '0';
	if (c >= 'a' && c <= 'f')
		return c - 'a' + 10;
	if (c >= 'A' && c <= 'F')
		return c - 'A' + 10;
	return -1;
}

static int theme_color_in(const char *v, uint32_t *argb) {
	uint32_t rgb = 0, a = 255;
	int digits = 0;

	for (int i = 0; i < 6; i++) {
		if (theme_hex(v[i]) < 0)
			return -1;
		rgb = rgb << 4 | (uint32_t)theme_hex(v[i]);
	}
	v += 6;
	if (*v && *v != ' ' && *v != '\t')
		return -1;
	while (*v == ' ' || *v == '\t')
		v++;
	if (*v) {
		for (a = 0; *v >= '0' && *v <= '9'; v++, digits++)
			a = a * 10 + (uint32_t)(*v - '0');
		while (*v == ' ' || *v == '\t')
			v++;
		if (!digits || digits > 3 || a > 255 || *v)
			return -1;
	}
	*argb = a << 24 | rgb;
	return 0;
}

static int theme_find(const struct theme *t, const char *name, int *at) {
	int lo = 0, hi = t->n;

	while (lo < hi) {
		int mid = (lo + hi) / 2, c = strcmp(t->c[t->sorted[mid]].name, name);

		if (!c) {
			*at = mid;
			return 1;
		}
		if (c < 0)
			lo = mid + 1;
		else
			hi = mid;
	}
	*at = lo;
	return 0;
}

static int theme_fail(struct theme *t, int err, int line) {
	t->err = err;
	t->err_line = line;
	return -2;
}

static int theme_check(struct theme *t, const struct tconf *g) {
	if (g->nblocks)
		return theme_fail(t, THEME_BLOCK, g->blocks[0].line);
	for (int i = 0; i < g->n; i++) {
		uint32_t argb;

		if (theme_color_in(g->items[i].value, &argb))
			return theme_fail(t, THEME_COLOR, g->items[i].line);
		for (int k = 0; k < i; k++)
			if (!strcmp(g->items[k].key, g->items[i].key)) {
				snprintf(t->err_text, sizeof(t->err_text), "%s",
				         g->items[i].key);
				return theme_fail(t, THEME_TWICE, g->items[i].line);
			}
	}
	return 0;
}

int theme_parse(struct theme *t, const char *text, size_t len) {
	struct tconf *g = malloc(sizeof(*g));
	int rc;

	t->err = t->err_line = 0;
	t->err_text[0] = 0;
	if (!g)
		return -1;
	if (tconf_parse(text, len, g)) {
		snprintf(t->err_text, sizeof(t->err_text), "%s", g->err);
		rc = theme_fail(t, THEME_SYNTAX, g->err_line);
	} else if (!(rc = theme_check(t, g))) {
		for (int i = 0; i < g->n; i++) {
			const struct tconf_item *it = &g->items[i];
			int at;

			if (!theme_find(t, it->key, &at)) {
				if (t->n == THEME_MAX)
					continue;
				memmove(t->sorted + at + 1, t->sorted + at,
				        (size_t)(t->n - at) * sizeof(*t->sorted));
				t->sorted[at] = (uint16_t)t->n;
				memcpy(t->c[t->n].name, it->key, sizeof(it->key));
				t->n++;
			}
			theme_color_in(it->value, &t->c[t->sorted[at]].argb);
		}
	}
	free(g);
	return rc;
}

uint32_t theme_get(const struct theme *t, const char *name, uint32_t fallback) {
	int at;

	if (!t || strlen(name) >= TCONF_NAME_MAX || !theme_find(t, name, &at))
		return fallback;
	return t->c[t->sorted[at]].argb;
}

uint32_t theme_resolve(const struct theme *t, const struct doc_color *c) {
	uint32_t argb =
	    0xffu << 24 | (uint32_t)c->c.r << 16 | (uint32_t)c->c.g << 8 | c->c.b;
	char name[12];

	if (c->c.kind == TTOA_TERMINAL) {
		snprintf(name, sizeof(name), "color%u", (unsigned)c->c.ref);
		argb = theme_get(t, name, argb);
	} else if (c->c.kind == TTOA_NAMED) {
		argb = theme_get(t, c->name, argb);
	}
	return ((argb >> 24) * c->c.alpha + 127) / 255 << 24 | (argb & 0xffffff);
}

void theme_palette(const struct theme *t, const struct doc *d, int f,
                   uint32_t *argb) {
	struct doc_color pal[TTOAP_PALETTE_MAX];

	doc_frame_palette(d, f, pal);
	for (int i = 0; i < d->npal; i++)
		argb[i] = theme_resolve(t, &pal[i]);
}

static int theme_terminal(const char *name) {
	int n = 0;

	if (strncmp(name, "color", 5) || !name[5] || (name[5] == '0' && name[6]))
		return -1;
	for (name += 5; *name >= '0' && *name <= '9' && n < 16; name++)
		n = n * 10 + *name - '0';
	return *name || n > 15 ? -1 : n;
}

int theme_picks(const struct theme *t, int *idx, int max) {
	int n = 0;

	for (int k = 0; k < 16 && n < max; k++)
		for (int i = 0; i < t->n; i++)
			if (theme_terminal(t->c[i].name) == k) {
				idx[n++] = i;
				break;
			}
	for (int i = 0; i < t->n && n < max; i++)
		if (theme_terminal(t->c[i].name) < 0 && !strchr(t->c[i].name, '.') &&
		    doc_name_ok(t->c[i].name))
			idx[n++] = i;
	return n;
}

void theme_pick(const struct theme *t, int i, struct doc_color *c) {
	const struct theme_color *tc = &t->c[i];
	int k = theme_terminal(tc->name);

	memset(c, 0, sizeof(*c));
	c->c.kind = k < 0 ? TTOA_NAMED : TTOA_TERMINAL;
	c->c.ref = (uint16_t)(k < 0 ? 0 : k);
	c->c.alpha = 255;
	c->c.r = (uint8_t)(tc->argb >> 16);
	c->c.g = (uint8_t)(tc->argb >> 8);
	c->c.b = (uint8_t)tc->argb;
	if (k < 0)
		memcpy(c->name, tc->name, strlen(tc->name));
}
