#include <stdio.h>
#include <string.h>

#include "keys.h"

#define K(c) {(uint32_t)(c), 0}
#define C(c) {(uint32_t)(c), KEY_CTRL}
#define SP K(' ')

static const struct binding keys_defaults[] = {
    {ACT_NEW, 1, {C('n')}},
    {ACT_OPEN, 1, {C('o')}},
    {ACT_SAVE, 1, {C('s')}},
    {ACT_SAVE_AS, 1, {C('S')}},
    {ACT_EXPORT, 1, {C('e')}},
    {ACT_QUIT, 1, {C('q')}},
    {ACT_UNDO, 1, {C('z')}},
    {ACT_UNDO, 1, {K('u')}},
    {ACT_REDO, 1, {C('Z')}},
    {ACT_REDO, 1, {C('y')}},
    {ACT_REDO, 1, {C('r')}},
    {ACT_CUT, 1, {C('x')}},
    {ACT_COPY, 1, {C('c')}},
    {ACT_COPY, 1, {K('y')}},
    {ACT_PASTE, 1, {C('v')}},
    {ACT_PUT, 1, {K('p')}},
    {ACT_CLEAR, 1, {K(KEY_DELETE)}},
    {ACT_SELECT_ALL, 1, {C('a')}},
    {ACT_SELECT_NONE, 1, {C('d')}},
    {ACT_SETTINGS, 1, {C(',')}},
    {ACT_ZOOM_IN, 1, {K('+')}},
    {ACT_ZOOM_IN, 1, {K('=')}},
    {ACT_ZOOM_OUT, 1, {K('-')}},
    {ACT_FRAME_PREV, 1, {K(',')}},
    {ACT_FRAME_NEXT, 1, {K('.')}},
    {ACT_PLAY, 1, {K(KEY_ENTER)}},
    {ACT_KEYS, 1, {K('?')}},
    {ACT_TOOL_PENCIL, 1, {K('b')}},
    {ACT_TOOL_ERASER, 1, {K('e')}},
    {ACT_TOOL_FILL, 1, {K('g')}},
    {ACT_TOOL_PICK, 1, {K('c')}},
    {ACT_TOOL_SELECT, 1, {K('m')}},
    {ACT_TOOL_WAND, 1, {K('w')}},
    {ACT_TOOL_DITHER, 1, {K('d')}},
    {ACT_TOOL_SHADE, 1, {K('s')}},
    {ACT_TOOL_LINE, 3, {SP, K('t'), K('l')}},
    {ACT_TOOL_RECT, 3, {SP, K('t'), K('r')}},
    {ACT_TOOL_ELLIPSE, 3, {SP, K('t'), K('e')}},
    {ACT_TOOL_REPLACE, 3, {SP, K('t'), K('c')}},
    {ACT_SIZE_DOWN, 1, {K('[')}},
    {ACT_SIZE_UP, 1, {K(']')}},
    {ACT_SWAP_COLORS, 1, {K('X')}},
    {ACT_PIXEL_PERFECT, 3, {SP, K('b'), K('p')}},
    {ACT_SYM_X, 3, {SP, K('b'), K('x')}},
    {ACT_SYM_Y, 3, {SP, K('b'), K('y')}},
    {ACT_FILLED, 3, {SP, K('b'), K('f')}},
    {ACT_LEFT, 1, {K('h')}},
    {ACT_LEFT, 1, {K(KEY_LEFT)}},
    {ACT_DOWN, 1, {K('j')}},
    {ACT_DOWN, 1, {K(KEY_DOWN)}},
    {ACT_UP, 1, {K('k')}},
    {ACT_UP, 1, {K(KEY_UP)}},
    {ACT_RIGHT, 1, {K('l')}},
    {ACT_RIGHT, 1, {K(KEY_RIGHT)}},
    {ACT_PEN_DOWN, 1, {K('i')}},
    {ACT_PEN_UP, 1, {K(KEY_ESC)}},
    {ACT_PAINT, 1, {K('r')}},
    {ACT_ERASE, 1, {K('x')}},
    {ACT_VISUAL, 1, {K('v')}},
    {ACT_NEW, 3, {SP, K('f'), K('n')}},
    {ACT_OPEN, 3, {SP, K('f'), K('o')}},
    {ACT_SAVE, 3, {SP, K('f'), K('s')}},
    {ACT_SAVE_AS, 3, {SP, K('f'), K('a')}},
    {ACT_EXPORT, 3, {SP, K('f'), K('e')}},
    {ACT_QUIT, 3, {SP, K('f'), K('q')}},
    {ACT_FLIP_H, 3, {SP, K('e'), K('h')}},
    {ACT_FLIP_V, 3, {SP, K('e'), K('v')}},
    {ACT_ROTATE_CW, 3, {SP, K('e'), K('r')}},
    {ACT_ROTATE_CCW, 3, {SP, K('e'), K('l')}},
    {ACT_SETTINGS, 3, {SP, K('e'), K('s')}},
    {ACT_GRID, 3, {SP, K('v'), K('g')}},
    {ACT_TILE_MODE, 3, {SP, K('v'), K('t')}},
    {ACT_ZOOM_FIT, 3, {SP, K('v'), K('f')}},
    {ACT_ZOOM_ONE, 3, {SP, K('v'), K('o')}},
    {ACT_THEME_VIEW, 3, {SP, K('v'), K('a')}},
    {ACT_THEME_BACK, 3, {SP, K('v'), K('b')}},
    {ACT_LAYER_NEW, 3, {SP, K('l'), K('n')}},
    {ACT_LAYER_DUP, 3, {SP, K('l'), K('d')}},
    {ACT_LAYER_DEL, 3, {SP, K('l'), K('x')}},
    {ACT_LAYER_UP, 3, {SP, K('l'), K('k')}},
    {ACT_LAYER_DOWN, 3, {SP, K('l'), K('j')}},
    {ACT_LAYER_MERGE, 3, {SP, K('l'), K('m')}},
    {ACT_LAYER_HIDE, 3, {SP, K('l'), K('h')}},
    {ACT_LAYER_LOCK, 3, {SP, K('l'), K('l')}},
    {ACT_LAYER_RENAME, 3, {SP, K('l'), K('r')}},
    {ACT_ANIM_NEW, 3, {SP, K('a'), K('n')}},
    {ACT_ANIM_DUP, 3, {SP, K('a'), K('d')}},
    {ACT_ANIM_DEL, 3, {SP, K('a'), K('x')}},
    {ACT_ANIM_UP, 3, {SP, K('a'), K('k')}},
    {ACT_ANIM_DOWN, 3, {SP, K('a'), K('j')}},
    {ACT_ANIM_RENAME, 3, {SP, K('a'), K('r')}},
    {ACT_ANIM_LOOP, 3, {SP, K('a'), K('l')}},
    {ACT_CYCLE, 3, {SP, K('a'), K('c')}},
    {ACT_FRAME_NEW, 3, {SP, K('r'), K('n')}},
    {ACT_FRAME_DUP, 3, {SP, K('r'), K('d')}},
    {ACT_FRAME_DEL, 3, {SP, K('r'), K('x')}},
    {ACT_FRAME_LEFT, 3, {SP, K('r'), K('h')}},
    {ACT_FRAME_RIGHT, 3, {SP, K('r'), K('l')}},
    {ACT_FRAME_TIME, 3, {SP, K('r'), K('t')}},
    {ACT_FRAME_COLORS, 3, {SP, K('r'), K('c')}},
};

static const struct {
	const char *name;
	uint32_t code;
	int text;
} keys_names[] = {
    {"space", ' ', TEXT_KEY_SPACE},
    {"esc", KEY_ESC, TEXT_KEY_ESC},
    {"enter", KEY_ENTER, TEXT_KEY_ENTER},
    {"tab", KEY_TAB, TEXT_KEY_TAB},
    {"backspace", KEY_BACKSPACE, TEXT_KEY_BACKSPACE},
    {"delete", KEY_DELETE, TEXT_KEY_DELETE},
    {"insert", KEY_INSERT, TEXT_KEY_INSERT},
    {"home", KEY_HOME, TEXT_KEY_HOME},
    {"end", KEY_END, TEXT_KEY_END},
    {"pgup", KEY_PGUP, TEXT_KEY_PGUP},
    {"pgdn", KEY_PGDN, TEXT_KEY_PGDN},
    {"up", KEY_UP, TEXT_KEY_UP},
    {"down", KEY_DOWN, TEXT_KEY_DOWN},
    {"left", KEY_LEFT, TEXT_KEY_LEFT},
    {"right", KEY_RIGHT, TEXT_KEY_RIGHT},
    {"plus", '+', -1},
    {"comma", ',', -1},
};

static const struct {
	const char *name;
	unsigned mod;
	int text;
} keys_mods[] = {
    {"ctrl", KEY_CTRL, TEXT_KEY_CTRL},
    {"alt", KEY_ALT, TEXT_KEY_ALT},
    {"shift", KEY_SHIFT, TEXT_KEY_SHIFT},
};

#define KEYS_NNAMES (int)(sizeof(keys_names) / sizeof(keys_names[0]))

void keys_default(struct keymap *m) {
	m->n = (int)(sizeof(keys_defaults) / sizeof(keys_defaults[0]));
	memcpy(m->b, keys_defaults, sizeof(keys_defaults));
}

static int keys_utf8(const char *s, size_t n, uint32_t *code) {
	const unsigned char *u = (const unsigned char *)s;
	int len = u[0] < 0x80 ? 1 : u[0] >= 0xf0 ? 4 : u[0] >= 0xe0 ? 3 : 2;
	uint32_t c = u[0] < 0x80    ? u[0]
	             : u[0] >= 0xf0 ? u[0] & 0x07u
	             : u[0] >= 0xe0 ? u[0] & 0x0fu
	                            : u[0] & 0x1fu;

	if ((u[0] >= 0x80 && u[0] < 0xc2) || u[0] > 0xf4 || n != (size_t)len)
		return -1;
	for (int i = 1; i < len; i++) {
		if ((u[i] & 0xc0) != 0x80)
			return -1;
		c = c << 6 | (u[i] & 0x3fu);
	}
	if ((len == 3 && c < 0x800) || (len == 4 && c < 0x10000) ||
	    (c >= 0xd800 && c < 0xe000) || c > 0x10ffff || c <= 0x20 ||
	    (c >= 0x7f && c < 0xa0))
		return -1;
	*code = c;
	return 0;
}

static int keys_word(const char *s, size_t n, const char *w) {
	return strlen(w) == n && !memcmp(s, w, n);
}

static int keys_chord(const char *s, size_t n, struct key *k) {
	size_t i = 0;

	k->mods = 0;
	for (;;) {
		const char *plus = memchr(s + i, '+', n - i);
		size_t w;
		int m;

		if (!plus || plus == s + n - 1)
			break;
		w = (size_t)(plus - (s + i));
		for (m = 0; m < 3 && !keys_word(s + i, w, keys_mods[m].name); m++)
			;
		if (m == 3 || k->mods & keys_mods[m].mod)
			return -1;
		k->mods |= keys_mods[m].mod;
		i += w + 1;
	}
	for (int j = 0; j < KEYS_NNAMES; j++)
		if (keys_word(s + i, n - i, keys_names[j].name)) {
			k->code = keys_names[j].code;
			goto named;
		}
	if (n - i >= 2 && (s[i] == 'f' || s[i] == 'F')) {
		int f = 0;
		size_t j;

		for (j = i + 1; j < n && s[j] >= '0' && s[j] <= '9' && f < 100; j++)
			f = f * 10 + s[j] - '0';
		if (j == n && f >= 1 && f <= 12 && s[i + 1] != '0') {
			k->code = KEY_F1 + (uint32_t)f - 1;
			goto named;
		}
	}
	if (keys_utf8(s + i, n - i, &k->code) < 0)
		return -1;
	if (k->mods & KEY_SHIFT) {
		if (k->code < 'a' || k->code > 'z')
			return -1;
		k->code -= 'a' - 'A';
		k->mods &= ~KEY_SHIFT;
	}
	return 0;
named:
	return k->code == ' ' && k->mods & KEY_SHIFT ? -1 : 0;
}

int keys_parse(const char *spec, int act, struct binding *out, int max) {
	int nb = 0;
	const char *p = spec;

	while (*p == ' ')
		p++;
	if (!*p)
		return 0;
	for (;;) {
		struct binding b = {act, 0, {{0, 0}}};

		for (;;) {
			size_t n = strcspn(p, " ,");

			if (!n || b.n == KEYS_SEQ || keys_chord(p, n, &b.k[b.n]) < 0)
				return -2;
			b.n++;
			p += n;
			while (*p == ' ')
				p++;
			if (!*p || *p == ',')
				break;
		}
		if (nb == max)
			return -2;
		out[nb++] = b;
		if (!*p)
			return nb;
		p++;
		while (*p == ' ')
			p++;
		if (!*p)
			return -2;
	}
}

static void keys_put(char *out, size_t len, size_t *k, const char *s) {
	for (; *s; s++, (*k)++)
		if (*k + 1 < len)
			out[*k] = *s;
}

static void keys_code(uint32_t c, char *buf) {
	if (c < 0x80) {
		buf[0] = (char)c;
		buf[1] = 0;
	} else if (c < 0x800) {
		buf[0] = (char)(0xc0 | c >> 6);
		buf[1] = (char)(0x80 | (c & 0x3f));
		buf[2] = 0;
	} else if (c < 0x10000) {
		buf[0] = (char)(0xe0 | c >> 12);
		buf[1] = (char)(0x80 | (c >> 6 & 0x3f));
		buf[2] = (char)(0x80 | (c & 0x3f));
		buf[3] = 0;
	} else {
		buf[0] = (char)(0xf0 | c >> 18);
		buf[1] = (char)(0x80 | (c >> 12 & 0x3f));
		buf[2] = (char)(0x80 | (c >> 6 & 0x3f));
		buf[3] = (char)(0x80 | (c & 0x3f));
		buf[4] = 0;
	}
}

static int keys_named(uint32_t c) {
	for (int j = 0; j < KEYS_NNAMES; j++)
		if (keys_names[j].code == c)
			return j;
	return -1;
}

size_t keys_format(const struct binding *b, int n, char *out, size_t len) {
	size_t k = 0;
	char buf[8];

	for (int i = 0; i < n; i++)
		for (int c = 0; c < b[i].n; c++) {
			const struct key *key = &b[i].k[c];
			int j = keys_named(key->code);

			if (i || c)
				keys_put(out, len, &k, c ? " " : ", ");
			for (int m = 0; m < 3; m++)
				if (key->mods & keys_mods[m].mod) {
					keys_put(out, len, &k, keys_mods[m].name);
					keys_put(out, len, &k, "+");
				}
			if (j >= 0) {
				keys_put(out, len, &k, keys_names[j].name);
			} else if (key->code >= KEY_F1 && key->code <= KEY_F12) {
				snprintf(buf, sizeof(buf), "f%u",
				         (unsigned)(key->code - KEY_F1 + 1));
				keys_put(out, len, &k, buf);
			} else {
				keys_code(key->code, buf);
				keys_put(out, len, &k, buf);
			}
		}
	if (len)
		out[k < len ? k : len - 1] = 0;
	return k;
}

size_t keys_show(const struct text *t, const struct binding *b, char *out,
                 size_t len) {
	size_t k = 0;
	char buf[24];

	for (int c = 0; c < b->n; c++) {
		const struct key *key = &b->k[c];
		int j = keys_named(key->code), upper = key->code >= 'A' &&
		                                       key->code <= 'Z' &&
		                                       key->mods & (KEY_CTRL | KEY_ALT);

		if (c)
			keys_put(out, len, &k, " ");
		for (int m = 0; m < 3; m++)
			if (key->mods & keys_mods[m].mod ||
			    (keys_mods[m].mod == KEY_SHIFT && upper)) {
				keys_put(out, len, &k, text_get(t, keys_mods[m].text));
				keys_put(out, len, &k, "+");
			}
		if (j >= 0 && keys_names[j].text >= 0) {
			keys_put(out, len, &k, text_get(t, keys_names[j].text));
		} else if (key->code >= KEY_F1 && key->code <= KEY_F12) {
			char num[4];
			const char *args[] = {num};

			snprintf(num, sizeof(num), "%u",
			         (unsigned)(key->code - KEY_F1 + 1));
			text_fill(buf, sizeof(buf), text_get(t, TEXT_KEY_F), args, 1);
			keys_put(out, len, &k, buf);
		} else {
			uint32_t code = key->code;

			if (key->mods & (KEY_CTRL | KEY_ALT) && code >= 'a' && code <= 'z')
				code -= 'a' - 'A';
			keys_code(code, buf);
			keys_put(out, len, &k, buf);
		}
	}
	if (len)
		out[k < len ? k : len - 1] = 0;
	return k;
}

int keys_of(const struct keymap *m, int act, struct binding *out, int max) {
	int n = 0;

	for (int i = 0; i < m->n && n < max; i++)
		if (m->b[i].act == act)
			out[n++] = m->b[i];
	return n;
}

static int keys_same(const struct key *a, const struct key *b) {
	return a->code == b->code && a->mods == b->mods;
}

static int keys_prefix(const struct binding *a, const struct binding *b) {
	int n = a->n < b->n ? a->n : b->n;

	for (int i = 0; i < n; i++)
		if (!keys_same(&a->k[i], &b->k[i]))
			return 0;
	return 1;
}

int keys_set(struct keymap *m, int act, const struct binding *b, int n,
             int *clash) {
	int kept = 0;

	*clash = -1;
	for (int i = 0; i < n; i++) {
		for (int j = 0; j < i; j++)
			if (keys_prefix(&b[i], &b[j])) {
				*clash = act;
				return -2;
			}
		for (int j = 0; j < m->n; j++)
			if (m->b[j].act != act && keys_prefix(&b[i], &m->b[j])) {
				*clash = m->b[j].act;
				return -2;
			}
	}
	for (int j = 0; j < m->n; j++)
		if (m->b[j].act != act)
			kept++;
	if (kept + n > KEYS_MAX)
		return -2;
	kept = 0;
	for (int j = 0; j < m->n; j++)
		if (m->b[j].act != act)
			m->b[kept++] = m->b[j];
	for (int i = 0; i < n; i++) {
		m->b[kept] = b[i];
		m->b[kept++].act = act;
	}
	m->n = kept;
	return 0;
}

int keys_feed(const struct keymap *m, struct keyseq *s, struct key k,
              int *count) {
	int found = -1, longer = 0;

	if (k.code == KEY_ESC && !k.mods && (s->n || s->count)) {
		memset(s, 0, sizeof(*s));
		return KEYS_NONE;
	}
	if (!s->n && !k.mods && k.code >= '0' && k.code <= '9' &&
	    (s->count || k.code != '0')) {
		s->count = s->count * 10 + (int)(k.code - '0');
		if (s->count > KEYS_COUNT_MAX)
			s->count = KEYS_COUNT_MAX;
		return KEYS_PENDING;
	}
	s->k[s->n++] = k;
	for (int i = 0; i < m->n; i++) {
		const struct binding *b = &m->b[i];
		int j;

		if (b->n < s->n)
			continue;
		for (j = 0; j < s->n && keys_same(&b->k[j], &s->k[j]); j++)
			;
		if (j < s->n)
			continue;
		if (b->n == s->n)
			found = b->act;
		else
			longer = 1;
	}
	if (found >= 0) {
		*count = s->count ? s->count : 1;
		memset(s, 0, sizeof(*s));
		return found;
	}
	if (longer && s->n < KEYS_SEQ)
		return KEYS_PENDING;
	memset(s, 0, sizeof(*s));
	return KEYS_NONE;
}
