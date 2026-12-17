#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <tundra/conf.h>

#include "settings.h"

static const char *const settings_buttons[] = {"icons", "labels", "both"};
static const char *const settings_flags[] = {
    "pressure_size", "pressure_density", "tilt", "grid"};
static const char *const settings_under[] = {"checker", "tundra"};

void settings_init(struct settings *s) {
	memset(s, 0, sizeof(*s));
	s->pressure_size = s->pressure_density = s->tilt = s->grid = 1;
	s->buttons = BUTTONS_ICONS;
	s->tmpl_scale = TEMPLATE_SCALE;
	keys_default(&s->keys);
}

static void settings_ws(struct settings *s, const struct text *t, int text,
                        void (*fill)(struct layout *)) {
	struct workspace *w = &s->w[s->nws++];

	snprintf(w->name, sizeof(w->name), "%s", text_get(t, text));
	fill(&w->lay);
}

void settings_workspaces(struct settings *s, const struct text *t) {
	s->nws = s->ws = 0;
	settings_ws(s, t, TEXT_WS_DRAW, layout_draw);
	settings_ws(s, t, TEXT_WS_ANIMATE, layout_animate);
}

static int *settings_flag(struct settings *s, const char *key) {
	int *flags[] = {&s->pressure_size, &s->pressure_density, &s->tilt,
	                &s->grid};

	for (int i = 0; i < 4; i++)
		if (!strcmp(key, settings_flags[i]))
			return flags[i];
	return NULL;
}

static int settings_fail(struct settings *s, int err, int line) {
	s->err = err;
	s->err_line = line;
	return -2;
}

static int settings_act(const char *name) {
	for (int a = 0; a < ACT_COUNT; a++)
		if (!strcmp(text_keys[act_texts[a]] + strlen("act."), name))
			return a;
	return -1;
}

static int settings_top(struct settings *s, const struct tconf_item *it,
                        int *current) {
	int *flag = settings_flag(s, it->key);
	char *end;
	long v;

	if (flag) {
		if (strcmp(it->value, "yes") && strcmp(it->value, "no"))
			return SETTINGS_VALUE;
		*flag = !strcmp(it->value, "yes");
	} else if (!strcmp(it->key, "language")) {
		if ((s->lang = text_lang(it->value)) < 0) {
			s->lang = 0;
			return SETTINGS_VALUE;
		}
	} else if (!strcmp(it->key, "buttons")) {
		int b;

		for (b = 0; b < 3 && strcmp(it->value, settings_buttons[b]); b++)
			;
		if (b == 3)
			return SETTINGS_VALUE;
		s->buttons = b;
	} else if (!strcmp(it->key, "background")) {
		v = strtol(it->value, &end, 16);
		if (!strcmp(it->value, settings_under[UNDER_CHECKER])) {
			s->under = UNDER_CHECKER;
		} else if (!strcmp(it->value, settings_under[UNDER_TUNDRA])) {
			s->under = UNDER_TUNDRA;
		} else if (strlen(it->value) == 6 && !*end && v >= 0) {
			s->under = UNDER_COLOR;
			s->under_argb = 0xff000000u | (uint32_t)v;
		} else {
			return SETTINGS_VALUE;
		}
	} else if (!strcmp(it->key, "template_scale")) {
		v = strtol(it->value, &end, 10);
		if (*end || end == it->value || v < 1 || v > TEMPLATE_SCALE_MAX)
			return SETTINGS_VALUE;
		s->tmpl_scale = (int)v;
	} else if (!strcmp(it->key, "current_workspace")) {
		v = strtol(it->value, &end, 10);
		if (*end || end == it->value || v < 0 || v >= SETTINGS_WS_MAX)
			return SETTINGS_VALUE;
		*current = (int)v;
	} else {
		return SETTINGS_KEY;
	}
	return 0;
}

static int settings_key(struct settings *s, const struct tconf_item *it) {
	struct binding b[KEYS_SEQ * 4];
	int a = settings_act(it->key), n, clash;

	if (a < 0)
		return SETTINGS_KEY;
	if ((n = keys_parse(it->value, a, b, (int)(sizeof(b) / sizeof(b[0])))) < 0)
		return SETTINGS_VALUE;
	if (keys_set(&s->keys, a, b, n, &clash) < 0) {
		s->err_act = clash;
		return SETTINGS_CLASH;
	}
	return 0;
}

static int settings_space(struct settings *s, const struct tconf_item *it) {
	struct workspace *w = &s->w[s->nws - 1];

	if (!strcmp(it->key, "name")) {
		if (!it->quoted || !doc_label_ok(it->value))
			return SETTINGS_VALUE;
		snprintf(w->name, sizeof(w->name), "%s", it->value);
		return 0;
	}
	if (layout_read(&w->lay, it->key, it->value) < 0)
		return !strcmp(it->key, "left") || !strcmp(it->key, "right") ||
		               !strcmp(it->key, "bottom") ||
		               !strcmp(it->key, "group") || !strcmp(it->key, "bar")
		           ? SETTINGS_VALUE
		           : SETTINGS_KEY;
	return 0;
}

static int settings_tmpl_ok(const char *name, int w, int h) {
	return doc_label_ok(name) && w >= 1 && w <= TTOA_SIZE_MAX && h >= 1 &&
	       h <= TTOA_SIZE_MAX;
}

static int settings_tmpl_item(struct settings *s, const struct tconf_item *it) {
	struct tmpl *t = &s->tmpl[s->ntmpl - 1];
	char *end;

	if (!strcmp(it->key, "name")) {
		if (!it->quoted || !doc_label_ok(it->value))
			return SETTINGS_VALUE;
		snprintf(t->name, sizeof(t->name), "%s", it->value);
		return 0;
	}
	if (strcmp(it->key, "size"))
		return SETTINGS_KEY;
	t->w = (int)strtol(it->value, &end, 10);
	if (end == it->value || *end != ' ')
		return SETTINGS_VALUE;
	t->h = (int)strtol(end, &end, 10);
	if (*end || t->w < 1 || t->w > TTOA_SIZE_MAX || t->h < 1 ||
	    t->h > TTOA_SIZE_MAX)
		return SETTINGS_VALUE;
	return 0;
}

static int settings_close(struct settings *s, int line) {
	struct workspace *w = &s->w[s->nws - 1];

	if (!w->name[0] || layout_ok(&w->lay) < 0)
		return settings_fail(s, SETTINGS_VALUE, line);
	return 0;
}

static int settings_begin(struct settings *s, const char *name, int line) {
	if (!strcmp(name, "workspace")) {
		if (s->nws == SETTINGS_WS_MAX)
			return settings_fail(s, SETTINGS_VALUE, line);
		memset(&s->w[s->nws++], 0, sizeof(*s->w));
	} else if (!strcmp(name, "template")) {
		if (s->ntmpl == SETTINGS_TMPL_MAX)
			return settings_fail(s, SETTINGS_VALUE, line);
		memset(&s->tmpl[s->ntmpl++], 0, sizeof(*s->tmpl));
	}
	return 0;
}

static int settings_end(struct settings *s, const char *name, int line) {
	if (!strcmp(name, "workspace"))
		return settings_close(s, line);
	if (!strcmp(name, "template") &&
	    !settings_tmpl_ok(s->tmpl[s->ntmpl - 1].name, s->tmpl[s->ntmpl - 1].w,
	                      s->tmpl[s->ntmpl - 1].h))
		return settings_fail(s, SETTINGS_VALUE, line);
	return 0;
}

int settings_read(struct settings *s, const char *text, size_t len) {
	struct tconf *g = malloc(sizeof(*g));
	int rc = 0, current = 0, block = -1;

	s->err = s->err_line = 0;
	s->err_act = -1;
	s->err_text[0] = 0;
	if (!g)
		return -1;
	if (tconf_parse(text, len, g)) {
		snprintf(s->err_text, sizeof(s->err_text), "%s", g->err);
		rc = settings_fail(s, SETTINGS_SYNTAX, g->err_line);
		goto out;
	}
	for (int i = 0; i < g->nblocks; i++)
		if (strcmp(g->blocks[i].name, "workspace") &&
		    strcmp(g->blocks[i].name, "template") &&
		    strcmp(g->blocks[i].name, "keys")) {
			rc = settings_fail(s, SETTINGS_KEY, g->blocks[i].line);
			goto out;
		}
	for (int i = 0; i < g->n; i++) {
		const struct tconf_item *it = &g->items[i];
		const char *bn = it->block < 0 ? "" : g->blocks[it->block].name;
		int err;

		if (it->block != block && block >= 0 &&
		    (rc = settings_end(s, g->blocks[block].name,
		                       g->blocks[block].line)) < 0)
			goto out;
		if (it->block != block && it->block >= 0 &&
		    (rc = settings_begin(s, bn, it->line)) < 0)
			goto out;
		block = it->block;
		if (it->block < 0)
			err = settings_top(s, it, &current);
		else if (!strcmp(bn, "keys"))
			err = settings_key(s, it);
		else if (!strcmp(bn, "template"))
			err = settings_tmpl_item(s, it);
		else
			err = settings_space(s, it);
		if (err) {
			rc = settings_fail(s, err, it->line);
			goto out;
		}
	}
	if (block >= 0 && (rc = settings_end(s, g->blocks[block].name,
	                                     g->blocks[block].line)) < 0)
		goto out;
	s->ws = current < s->nws ? current : 0;
out:
	free(g);
	return rc;
}

static void settings_put(char *out, size_t n, size_t *k, const char *s) {
	for (; *s; s++, (*k)++)
		if (*k + 1 < n)
			out[*k] = *s;
}

static void settings_kv(char *out, size_t n, size_t *k, const char *indent,
                        const char *key, const char *value, int quote) {
	settings_put(out, n, k, indent);
	settings_put(out, n, k, key);
	settings_put(out, n, k, " = ");
	if (quote)
		settings_put(out, n, k, "\"");
	for (const char *p = value; quote && *p; p++) {
		char esc[5];

		if (*p == '"' || *p == '\\') {
			esc[0] = '\\';
			esc[1] = *p;
			esc[2] = 0;
		} else if ((unsigned char)*p < 0x20) {
			snprintf(esc, sizeof(esc), "\\x%02x", (unsigned char)*p);
		} else {
			esc[0] = *p;
			esc[1] = 0;
		}
		settings_put(out, n, k, esc);
	}
	if (!quote)
		settings_put(out, n, k, value);
	settings_put(out, n, k, quote ? "\"\n" : "\n");
}

static void settings_block(char *out, size_t n, size_t *k, const char *name) {
	settings_put(out, n, k, "\n");
	settings_put(out, n, k, name);
	settings_put(out, n, k, " {\n");
}

static int settings_changed(const struct settings *s, const struct keymap *def,
                            int a) {
	struct binding x[KEYS_MAX], y[KEYS_MAX];
	int nx = keys_of(&s->keys, a, x, KEYS_MAX),
	    ny = keys_of(def, a, y, KEYS_MAX);

	if (nx != ny)
		return 1;
	for (int i = 0; i < nx; i++)
		if (x[i].n != y[i].n ||
		    memcmp(x[i].k, y[i].k, (size_t)x[i].n * sizeof(x[i].k[0])))
			return 1;
	return 0;
}

size_t settings_write(const struct settings *s, char *out, size_t n) {
	static struct keymap def;
	static struct binding b[KEYS_MAX];
	char num[16], spec[TCONF_VALUE_MAX];
	int flags[] = {s->pressure_size, s->pressure_density, s->tilt, s->grid};
	int keys = 0;
	size_t k = 0;

	settings_kv(out, n, &k, "", "language", text_langs[s->lang].code, 0);
	for (int i = 0; i < 4; i++)
		settings_kv(out, n, &k, "", settings_flags[i], flags[i] ? "yes" : "no",
		            0);
	settings_kv(out, n, &k, "", "buttons", settings_buttons[s->buttons], 0);
	if (s->under == UNDER_COLOR)
		snprintf(num, sizeof(num), "%06x",
		         (unsigned)(s->under_argb & 0xffffffu));
	settings_kv(out, n, &k, "", "background",
	            s->under == UNDER_COLOR ? num : settings_under[s->under], 0);
	snprintf(num, sizeof(num), "%d", s->tmpl_scale);
	settings_kv(out, n, &k, "", "template_scale", num, 0);
	snprintf(num, sizeof(num), "%d", s->ws);
	settings_kv(out, n, &k, "", "current_workspace", num, 0);
	for (int w = 0; w < s->nws; w++) {
		settings_block(out, n, &k, "workspace");
		settings_kv(out, n, &k, "\t", "name", s->w[w].name, 1);
		k += layout_write(&s->w[w].lay, k < n ? out + k : NULL,
		                  k < n ? n - k : 0);
		settings_put(out, n, &k, "}\n");
	}
	for (int t = 0; t < s->ntmpl; t++) {
		settings_block(out, n, &k, "template");
		settings_kv(out, n, &k, "\t", "name", s->tmpl[t].name, 1);
		snprintf(num, sizeof(num), "%d%c%d", s->tmpl[t].w, ' ', s->tmpl[t].h);
		settings_kv(out, n, &k, "\t", "size", num, 0);
		settings_put(out, n, &k, "}\n");
	}
	keys_default(&def);
	for (int a = 0; a < ACT_COUNT; a++) {
		int nb;

		if (!settings_changed(s, &def, a))
			continue;
		if (!keys++)
			settings_block(out, n, &k, "keys");
		nb = keys_of(&s->keys, a, b, KEYS_MAX);
		keys_format(b, nb, spec, sizeof(spec));
		settings_kv(out, n, &k, "\t", text_keys[act_texts[a]] + strlen("act."),
		            spec, 1);
	}
	if (keys)
		settings_put(out, n, &k, "}\n");
	if (n)
		out[k < n ? k : n - 1] = 0;
	return k;
}

int settings_ws_add(struct settings *s, int from, const char *name) {
	if (s->nws == SETTINGS_WS_MAX || from < 0 || from >= s->nws ||
	    !doc_label_ok(name))
		return -2;
	s->w[s->nws] = s->w[from];
	snprintf(s->w[s->nws].name, sizeof(s->w[0].name), "%s", name);
	return s->nws++;
}

int settings_ws_del(struct settings *s, int i) {
	if (s->nws < 2 || i < 0 || i >= s->nws)
		return -2;
	memmove(s->w + i, s->w + i + 1, (size_t)(s->nws - i - 1) * sizeof(*s->w));
	memset(&s->w[--s->nws], 0, sizeof(*s->w));
	if (s->ws > i || s->ws == s->nws)
		s->ws--;
	return 0;
}

int settings_ws_name(struct settings *s, int i, const char *name) {
	if (i < 0 || i >= s->nws || !doc_label_ok(name))
		return -2;
	snprintf(s->w[i].name, sizeof(s->w[i].name), "%s", name);
	return 0;
}

int settings_tmpl_add(struct settings *s, const char *name, int w, int h) {
	if (s->ntmpl == SETTINGS_TMPL_MAX || !settings_tmpl_ok(name, w, h))
		return -2;
	s->ntmpl++;
	settings_tmpl_set(s, s->ntmpl - 1, name, w, h);
	return s->ntmpl - 1;
}

int settings_tmpl_set(struct settings *s, int i, const char *name, int w,
                      int h) {
	if (i < 0 || i >= s->ntmpl || !settings_tmpl_ok(name, w, h))
		return -2;
	snprintf(s->tmpl[i].name, sizeof(s->tmpl[i].name), "%s", name);
	s->tmpl[i].w = w;
	s->tmpl[i].h = h;
	return 0;
}

int settings_tmpl_del(struct settings *s, int i) {
	if (i < 0 || i >= s->ntmpl)
		return -2;
	memmove(s->tmpl + i, s->tmpl + i + 1,
	        (size_t)(s->ntmpl - i - 1) * sizeof(*s->tmpl));
	memset(&s->tmpl[--s->ntmpl], 0, sizeof(*s->tmpl));
	return 0;
}
