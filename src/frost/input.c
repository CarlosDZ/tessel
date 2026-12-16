#include <string.h>

#include "input.h"

#define SEQ_MAX 64
#define FIELDS 8

struct csi {
	unsigned char prefix, final;
	long f[FIELDS][3];
	int ns[FIELDS];
};

static const uint32_t keypad[] = {
    '0',      '1',       '2',      '3',      '4',      '5',        '6',
    '7',      '8',       '9',      '.',      '/',      '*',        '-',
    '+',      KEY_ENTER, '=',      0,        KEY_LEFT, KEY_RIGHT,  KEY_UP,
    KEY_DOWN, KEY_PGUP,  KEY_PGDN, KEY_HOME, KEY_END,  KEY_INSERT, KEY_DELETE,
};

#define KEYPAD_FIRST 57399

void input_init(struct input *in) { memset(in, 0, sizeof(*in)); }

size_t input_feed(struct input *in, const void *p, size_t n) {
	if (in->pos) {
		memmove(in->buf, in->buf + in->pos, in->n - in->pos);
		in->n -= in->pos;
		in->pos = 0;
	}
	if (n > sizeof(in->buf) - in->n)
		n = sizeof(in->buf) - in->n;
	memcpy(in->buf + in->n, p, n);
	in->n += n;
	return n;
}

static unsigned in_mods(long m) {
	unsigned b = m > 1 ? (unsigned)(m - 1) : 0, r = 0;

	if (b & 1)
		r |= KEY_SHIFT;
	if (b & 2)
		r |= KEY_ALT;
	if (b & 4)
		r |= KEY_CTRL;
	return r;
}

static int in_key(struct in_event *ev, int kind, uint32_t code, unsigned mods) {
	memset(ev, 0, sizeof(*ev));
	ev->kind = kind;
	if ((mods & KEY_SHIFT) && code >= 'a' && code <= 'z') {
		code -= 'a' - 'A';
		mods &= ~KEY_SHIFT;
	}
	ev->key.code = code;
	ev->key.mods = mods;
	return 1;
}

static int in_utf8(const unsigned char *p, size_t n, uint32_t *cp) {
	int len = p[0] < 0x80             ? 1
	          : (p[0] & 0xe0) == 0xc0 ? 2
	          : (p[0] & 0xf0) == 0xe0 ? 3
	          : (p[0] & 0xf8) == 0xf0 ? 4
	                                  : 0;
	uint32_t c;

	if (!len)
		return -1;
	if ((size_t)len > n)
		return 0;
	c = len == 1   ? p[0]
	    : len == 2 ? p[0] & 0x1fu
	    : len == 3 ? p[0] & 0x0fu
	               : p[0] & 7u;
	for (int i = 1; i < len; i++) {
		if ((p[i] & 0xc0) != 0x80)
			return -1;
		c = c << 6 | (p[i] & 0x3fu);
	}
	*cp = c;
	return len;
}

static int in_plain(const unsigned char *p, size_t n, struct in_event *ev) {
	static const char ctl[] = "\\]^_";
	uint32_t cp;
	int len;

	switch (p[0]) {
	case 0x0d:
	case 0x0a:
		return in_key(ev, IN_KEY, KEY_ENTER, 0);
	case 0x09:
		return in_key(ev, IN_KEY, KEY_TAB, 0);
	case 0x7f:
	case 0x08:
		return in_key(ev, IN_KEY, KEY_BACKSPACE, 0);
	case 0x00:
		return in_key(ev, IN_KEY, ' ', KEY_CTRL);
	}
	if (p[0] < 0x1b)
		return in_key(ev, IN_KEY, 'a' + p[0] - 1u, KEY_CTRL);
	if (p[0] > 0x1b && p[0] < 0x20)
		return in_key(ev, IN_KEY, (uint32_t)ctl[p[0] - 0x1c], KEY_CTRL);
	len = in_utf8(p, n, &cp);
	if (len <= 0)
		return len;
	in_key(ev, IN_KEY, cp, 0);
	return len;
}

static size_t in_csi(const unsigned char *p, size_t n, struct csi *c) {
	size_t i = 2;
	int fi = 0, si = 0;

	memset(c, 0, sizeof(*c));
	if (i < n && p[i] >= '<' && p[i] <= '?')
		c->prefix = p[i++];
	for (; i < n && i < SEQ_MAX; i++) {
		unsigned char b = p[i];

		if (b >= '0' && b <= '9') {
			if (fi < FIELDS && si < 3) {
				if (c->f[fi][si] < 100000000)
					c->f[fi][si] = c->f[fi][si] * 10 + (b - '0');
				if (c->ns[fi] <= si)
					c->ns[fi] = si + 1;
			}
		} else if (b == ';') {
			fi++;
			si = 0;
		} else if (b == ':') {
			si++;
		} else if (b >= 0x40 && b <= 0x7e) {
			c->final = b;
			return i + 1;
		} else if (b < 0x20 || b > 0x3f) {
			return i;
		}
	}
	return i >= SEQ_MAX ? i : 0;
}

static long in_f(const struct csi *c, int f, int s, long def) {
	return c->ns[f] > s ? c->f[f][s] : def;
}

static int in_mouse(const struct csi *c, struct in_event *ev) {
	static const int buttons[4] = {0, 2, 1, -1};
	long b = in_f(c, 0, 0, 0);
	int low = (int)(b & 3);

	memset(ev, 0, sizeof(*ev));
	ev->kind = IN_POINTER;
	ev->pev.x = (int)in_f(c, 1, 0, 1) - 1;
	ev->pev.y = (int)in_f(c, 2, 0, 1) - 1;
	ev->pev.mods = (b & 4 ? KEY_SHIFT : 0) | (b & 8 ? KEY_ALT : 0) |
	               (b & 16 ? KEY_CTRL : 0);
	ev->pev.button = buttons[low];
	if (b & 128)
		return 0;
	if (b & 64) {
		if (c->final == 'm' || (b & 32) || low > 1)
			return 0;
		ev->pev.kind = PEV_WHEEL;
		ev->pev.wheel = low ? -1 : 1;
		return 1;
	}
	if (b & 32) {
		ev->pev.kind = PEV_MOVE;
		return 1;
	}
	if (low == 3)
		return 0;
	ev->pev.kind = c->final == 'M' ? PEV_DOWN : PEV_UP;
	return 1;
}

static int in_kitty(const struct csi *c, struct in_event *ev) {
	long code = in_f(c, 0, 0, 0);
	unsigned mods = in_mods(in_f(c, 1, 0, 1));

	if (in_f(c, 1, 1, 1) == 3)
		return 0;
	switch (code) {
	case 27:
		return in_key(ev, IN_KEY, KEY_ESC, mods);
	case 13:
		return in_key(ev, IN_KEY, KEY_ENTER, mods);
	case 9:
		return in_key(ev, IN_KEY, KEY_TAB, mods);
	case 127:
	case 8:
		return in_key(ev, IN_KEY, KEY_BACKSPACE, mods);
	}
	if (code >= KEYPAD_FIRST &&
	    code < KEYPAD_FIRST + (long)(sizeof(keypad) / sizeof(keypad[0])) &&
	    keypad[code - KEYPAD_FIRST])
		return in_key(ev, IN_KEY, keypad[code - KEYPAD_FIRST], mods);
	if (code < 0x20 || code >= 57344 || (code >= 0xd800 && code < 0xe000) ||
	    code > 0x10ffff)
		return 0;
	return in_key(ev, IN_KEY, (uint32_t)code, mods);
}

static int in_tilde(struct input *in, long n, unsigned mods,
                    struct in_event *ev) {
	switch (n) {
	case 1:
	case 7:
		return in_key(ev, IN_KEY, KEY_HOME, mods);
	case 2:
		return in_key(ev, IN_KEY, KEY_INSERT, mods);
	case 3:
		return in_key(ev, IN_KEY, KEY_DELETE, mods);
	case 4:
	case 8:
		return in_key(ev, IN_KEY, KEY_END, mods);
	case 5:
		return in_key(ev, IN_KEY, KEY_PGUP, mods);
	case 6:
		return in_key(ev, IN_KEY, KEY_PGDN, mods);
	case 200:
		in->paste = 1;
		return 0;
	case 201:
		in->paste = 0;
		return 0;
	}
	if (n >= 11 && n <= 15)
		return in_key(ev, IN_KEY, KEY_F1 + (uint32_t)(n - 11), mods);
	if (n >= 17 && n <= 21)
		return in_key(ev, IN_KEY, KEY_F1 + 5 + (uint32_t)(n - 17), mods);
	if (n == 23 || n == 24)
		return in_key(ev, IN_KEY, KEY_F1 + 10 + (uint32_t)(n - 23), mods);
	return 0;
}

static int in_final(unsigned char f, unsigned mods, struct in_event *ev) {
	static const char finals[] = {'A', 'B', 'C', 'D', 'H', 'F',
	                              'P', 'Q', 'R', 'S', 0};
	static const uint32_t codes[] = {
	    KEY_UP,  KEY_DOWN, KEY_RIGHT,  KEY_LEFT,   KEY_HOME,
	    KEY_END, KEY_F1,   KEY_F1 + 1, KEY_F1 + 2, KEY_F1 + 3};
	const char *at = f ? strchr(finals, f) : NULL;

	if (!at)
		return 0;
	return in_key(ev, IN_KEY, codes[at - finals], mods);
}

static int in_do_csi(struct input *in, const struct csi *c,
                     struct in_event *ev) {
	unsigned mods = in_mods(in_f(c, 1, 0, 1));

	if (c->prefix == '<' && (c->final == 'M' || c->final == 'm'))
		return in_mouse(c, ev);
	if (c->prefix)
		return 0;
	switch (c->final) {
	case 'u':
		return in_kitty(c, ev);
	case '~':
		return in_tilde(in, in_f(c, 0, 0, 0), mods, ev);
	case 'Z':
		return in_key(ev, IN_KEY, KEY_TAB, KEY_SHIFT);
	case 't':
		if (in_f(c, 0, 0, 0) != 6 || c->ns[2] < 1)
			return 0;
		memset(ev, 0, sizeof(*ev));
		ev->kind = IN_CELL;
		ev->ch = (int)in_f(c, 1, 0, 0);
		ev->cw = (int)in_f(c, 2, 0, 0);
		return ev->cw > 0 && ev->ch > 0;
	}
	return in_final(c->final, mods, ev);
}

static size_t in_string(const unsigned char *p, size_t n) {
	for (size_t i = 2; i < n; i++) {
		if (p[i] == 0x07)
			return i + 1;
		if (p[i] == 0x1b && i + 1 < n && p[i + 1] == '\\')
			return i + 2;
	}
	return n >= INPUT_BUF / 2 ? n : 0;
}

static int in_paste(struct input *in, const unsigned char *p, size_t n,
                    struct in_event *ev, size_t *used) {
	static const char end[] = "\x1b[201~";
	size_t k = n < sizeof(end) - 1 ? n : sizeof(end) - 1;
	uint32_t cp;
	int len;

	*used = 0;
	if (p[0] == 0x1b) {
		if (memcmp(p, end, k)) {
			*used = 1;
		} else if (k == sizeof(end) - 1) {
			in->paste = 0;
			*used = k;
		}
		return 0;
	}
	if (!(len = in_utf8(p, n, &cp)))
		return 0;
	*used = len < 0 ? 1 : (size_t)len;
	if (len < 0 || cp < 0x20 || cp == 0x7f)
		return 0;
	return in_key(ev, IN_PASTE, cp, 0);
}

int input_next(struct input *in, struct in_event *ev) {
	for (;;) {
		const unsigned char *p = in->buf + in->pos;
		size_t n = in->n - in->pos, used = 0;
		int got = 0, k;

		if (!n)
			return 0;
		if (in->paste) {
			got = in_paste(in, p, n, ev, &used);
			if (!used)
				return 0;
		} else if (p[0] != 0x1b) {
			if (!(k = in_plain(p, n, ev)))
				return 0;
			used = (size_t)(k > 0 ? k : -k);
			got = k > 0;
		} else if (n < 2) {
			return 0;
		} else if (p[1] == '[') {
			struct csi c;

			if (!(used = in_csi(p, n, &c)))
				return 0;
			got = c.final && in_do_csi(in, &c, ev);
		} else if (p[1] == 'O') {
			if (n < 3)
				return 0;
			used = 3;
			got = in_final(p[2], 0, ev);
		} else if (p[1] == '_' || p[1] == ']' || p[1] == 'P') {
			if (!(used = in_string(p, n)))
				return 0;
		} else if (p[1] == 0x1b) {
			used = 1;
			got = in_key(ev, IN_KEY, KEY_ESC, 0);
		} else {
			if (!(k = in_plain(p + 1, n - 1, ev)))
				return 0;
			used = 1 + (size_t)(k > 0 ? k : -k);
			got = k > 0;
			ev->key.mods |= KEY_ALT;
		}
		in->pos += used;
		if (got)
			return 1;
	}
}

int input_waiting(const struct input *in) { return in->n > in->pos; }

int input_flush(struct input *in, struct in_event *ev) {
	int esc = in->n - in->pos == 1 && in->buf[in->pos] == 0x1b && !in->paste;

	if (in->paste)
		return 0;
	in->pos = in->n;
	return esc ? in_key(ev, IN_KEY, KEY_ESC, 0) : 0;
}
