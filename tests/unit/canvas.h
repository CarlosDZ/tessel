#ifndef TESSEL_CANVAS_H
#define TESSEL_CANVAS_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define W 16
#define H 8

static struct doc_color pal4[4] = {
    {{TTOA_FIXED, 0, 0, 0, 0, 0, 0}, ""},
    {{TTOA_FIXED, 255, 255, 0, 0, 0, 0}, ""},
    {{TTOA_FIXED, 255, 0, 255, 0, 0, 0}, ""},
    {{TTOA_FIXED, 255, 0, 0, 255, 0, 0}, ""},
};

static inline struct doc *setup(const char *const *rows) {
	static const struct doc_ramp ramps[2] = {{"Warm", 3, {1, 2, 3}},
	                                         {"Odd", 2, {3, 1}}};
	struct doc *d;

	if (doc_new(&d, W, H, pal4, 4, "Line") < 0 || doc_reserve_ramps(d) < 0)
		abort();
	memcpy(d->ramps, ramps, sizeof(ramps));
	d->nramps = 2;
	doc_begin(d);
	for (int y = 0; y < H && rows[y]; y++)
		for (int x = 0; x < W; x++)
			if (rows[y][x] != '.')
				doc_put(d, 0, 0, x, y, rows[y][x] - '0');
	doc_end(d);
	doc_flush(d);
	return d;
}

static inline int canvas_int(const char **p) {
	char *end;
	int v = (int)strtol(*p, &end, 10);

	*p = end;
	return v;
}

static inline void play(struct ed *e, const char *events) {
	const char *p = events;

	while (*p) {
		struct ev ev = {.kind = EV_CANCEL};
		char kind = *p++;

		ev.kind = kind == 'd'   ? EV_DOWN
		          : kind == 'm' ? EV_MOVE
		          : kind == 'u' ? EV_UP
		                        : EV_CANCEL;
		if (*p == 'r') {
			ev.button = 1;
			p++;
		}
		if (*p == 'e') {
			ev.eraser = 1;
			p++;
		}
		if (*p == '!') {
			ev.mods = MOD_SHIFT;
			p++;
		}
		ev.x = canvas_int(&p);
		p++;
		ev.y = canvas_int(&p);
		if (*p == '@') {
			p++;
			ev.axes |= AXIS_PRESSURE;
			ev.pressure = canvas_int(&p);
		}
		if (*p == '/') {
			p++;
			ev.axes |= AXIS_TILT;
			ev.tilt_x = canvas_int(&p);
			p++;
			ev.tilt_y = canvas_int(&p);
		}
		while (*p == ' ')
			p++;
		ed_event(e, &ev);
	}
}

static inline int matches(const struct doc *d, const char *const *rows,
                          int print) {
	int ok = 1;

	for (int y = 0; y < H; y++)
		for (int x = 0; x < W; x++) {
			int want = rows[y] && rows[y][x] != '.' ? rows[y][x] - '0' : 0;

			ok &= doc_get(d, 0, 0, x, y) == want;
		}
	if (!ok && print)
		for (int y = 0; y < H; y++) {
			printf("#   ");
			for (int x = 0; x < W; x++) {
				int v = doc_get(d, 0, 0, x, y);

				putchar(v ? '0' + v : '.');
			}
			printf("   %s\n", rows[y] ? rows[y] : "");
		}
	return ok;
}

static inline int consistent(const struct doc *d) {
	size_t cap = (size_t)d->nframes * (size_t)d->ncells, n = 0;
	uint8_t (*seen)[TILE_PX] = malloc((cap ? cap : 1) * sizeof(*seen));
	int ok = seen != NULL;

	for (int f = 0; ok && f < d->nframes; f++)
		for (int cell = 0; ok && cell < d->ncells; cell++) {
			uint8_t t[TILE_PX] = {0}, v[4][TILE_PX];
			int best = 0, any = 0, dup = 0;

			for (int p = 0; p < TILE_PX; p++) {
				int x = cell % d->cols * 8 + p % 8,
				    y = cell / d->cols * 8 + p / 8;

				for (int l = 0; l < d->nlayers && !t[p]; l++)
					if (!(d->layers[l].flags & DOC_HIDDEN))
						t[p] = (uint8_t)doc_get(d, f, l, x, y);
				if (x < d->w && y < d->h && doc_pixel(d, f, x, y) != t[p])
					ok = 0;
				any |= t[p];
			}
			if (!any)
				continue;
			for (int k = 0; k < 4; k++) {
				tile_orient(t, k, v[k]);
				if (memcmp(v[k], v[best], TILE_PX) < 0)
					best = k;
			}
			for (size_t i = 0; i < n && !dup; i++)
				dup = !memcmp(seen[i], v[best], TILE_PX);
			if (!dup)
				memcpy(seen[n++], v[best], TILE_PX);
		}
	free(seen);
	return ok && (int)n == doc_tiles(d);
}

#endif
