#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <tundra/conf.h>

#include "text.h"

int text_lang(const char *code) {
	for (int i = 0; i < text_nlangs; i++)
		if (!strcmp(text_langs[i].code, code))
			return i;
	return -1;
}

int text_id(const char *key) {
	for (int i = 0; i < TEXT_COUNT; i++)
		if (!strcmp(text_keys[i], key))
			return i;
	return -1;
}

static int text_key(const struct tconf *g, const struct tconf_item *it) {
	char key[2 * TCONF_NAME_MAX];
	size_t b = 0;

	if (it->block >= 0) {
		b = strlen(g->blocks[it->block].name);
		memcpy(key, g->blocks[it->block].name, b);
		key[b++] = '.';
	}
	memcpy(key + b, it->key, strlen(it->key) + 1);
	return text_id(key);
}

static int text_parse(struct text *t, struct tconf *g,
                      const struct text_lang *l, char **at) {
	if (tconf_parse(l->data, l->len, g)) {
		t->err_line = g->err_line;
		return -2;
	}
	for (int i = 0; i < g->n; i++) {
		int id = text_key(g, &g->items[i]);

		if (id < 0 || !g->items[i].quoted) {
			t->err_line = g->items[i].line;
			return -2;
		}
		if (at) {
			memcpy(*at, g->items[i].value, g->items[i].len + 1);
			t->s[id] = *at;
			*at += g->items[i].len + 1;
		}
	}
	return 0;
}

static size_t text_size(const struct tconf *g) {
	size_t n = 0;

	for (int i = 0; i < g->n; i++)
		n += g->items[i].len + 1;
	return n;
}

static int text_load_from(struct text *t, const struct text_lang *langs,
                          int nlangs, int lang) {
	struct tconf *g;
	char *pool, *at;
	size_t n;
	int rc = -1;

	memset(t, 0, sizeof(*t));
	t->lang = lang;
	if (lang < 0 || lang >= nlangs)
		return -2;
	if (!(g = malloc(sizeof(*g))))
		return -1;
	if ((rc = text_parse(t, g, &langs[0], NULL)) < 0)
		goto out;
	n = text_size(g);
	if (lang && (rc = text_parse(t, g, &langs[lang], NULL)) < 0) {
		t->err = lang;
		goto out;
	}
	n += lang ? text_size(g) : 0;
	rc = -1;
	if (!(pool = malloc(n)))
		goto out;
	at = pool;
	text_parse(t, g, &langs[0], &at);
	if (lang)
		text_parse(t, g, &langs[lang], &at);
	t->pool = pool;
	rc = 0;
out:
	free(g);
	return rc;
}

int text_load(struct text *t, int lang) {
	return text_load_from(t, text_langs, text_nlangs, lang);
}

void text_free(struct text *t) {
	free(t->pool);
	t->pool = NULL;
}

const char *text_get(const struct text *t, int id) {
	const char *s = id >= 0 && id < TEXT_COUNT ? t->s[id] : NULL;

	return s ? s : "";
}

static size_t text_cut(const char *s, size_t e) {
	size_t lead = e, need;

	while (lead > 0 && ((unsigned char)s[lead - 1] & 0xc0) == 0x80)
		lead--;
	if (!lead)
		return e;
	lead--;
	need = (unsigned char)s[lead] >= 0xf0   ? 4
	       : (unsigned char)s[lead] >= 0xe0 ? 3
	       : (unsigned char)s[lead] >= 0xc0 ? 2
	                                        : 1;
	return e - lead < need ? lead : e;
}

size_t text_fill(char *out, size_t n, const char *tmpl, const char *const *args,
                 int nargs) {
	size_t k = 0;

	for (const char *p = tmpl; *p; p++) {
		const char *put = p;
		size_t len = 1;

		if (p[0] == '{' && p[1] >= '1' && p[1] <= '9' && p[2] == '}') {
			int a = p[1] - '1';

			put = a < nargs && args[a] ? args[a] : "";
			len = strlen(put);
			p += 2;
		}
		for (size_t i = 0; i < len; i++, k++)
			if (k + 1 < n)
				out[k] = put[i];
	}
	if (k < n)
		out[k] = 0;
	else if (n)
		out[text_cut(out, n - 1)] = 0;
	return k;
}

int text_name(int lang, char *out, size_t n) {
	struct tconf *g;
	int rc = -2;

	if (n)
		out[0] = 0;
	if (lang < 0 || lang >= text_nlangs)
		return -2;
	if (!(g = malloc(sizeof(*g))))
		return -1;
	if (!tconf_parse(text_langs[lang].data, text_langs[lang].len, g))
		for (int i = 0; i < g->n; i++)
			if (text_key(g, &g->items[i]) == TEXT_LANG_NAME) {
				snprintf(out, n, "%s", g->items[i].value);
				rc = 0;
				break;
			}
	free(g);
	return rc;
}
