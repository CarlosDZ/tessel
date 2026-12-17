#ifndef TESSEL_SCENE_H
#define TESSEL_SCENE_H

#include <stddef.h>
#include <stdint.h>

#include "app.h"
#include "icons.h"

#define SCENE_LAYERS 48
#define SCENE_SHAPES 960
#define SCENE_LINES 192

#define SCENE_CANVAS 1
#define SCENE_PREVIEW 2
#define SCENE_CHECKER 3
#define SCENE_REF 4
#define SCENE_TRACE 5
#define SCENE_IMAGES 6
#define SCENE_ICONS 6
#define SCENE_ICON_TONES 3
#define SCENE_UNIT 64
#define SCENE_CHECKER_PX 8

#define SC_BOLD 1
#define SC_DIM 2

enum tone {
	TONE_NONE,
	TONE_BACKGROUND,
	TONE_SURFACE,
	TONE_RAISED,
	TONE_TEXT,
	TONE_DIM,
	TONE_BORDER,
	TONE_FOCUS,
	TONE_ACCENT,
	TONE_ALERT,
	TONE_GRID,
	TONE_ARGB
};

struct sc_color {
	int tone;
	uint32_t argb;
};

enum sc_kind { SC_RECT, SC_DRAW, SC_ICON };

struct sc_shape {
	int kind;
	struct rect r;
	struct sc_color fill, line;
	int line_px, radius;
	int image, scale, ix, iy, fade;
};

struct sc_cell {
	uint32_t cp;
	uint8_t attr;
};

struct sc_layer {
	int first, n;
	struct rect box;
};

struct scene {
	int cols, rows, cw, ch;
	struct sc_cell *cell;
	size_t cap_cell;
	struct sc_shape s[SCENE_SHAPES];
	int ns, dropped;
	struct sc_layer l[SCENE_LAYERS];
	int nl;
	int canvas_frame, preview_frame;
	const struct ref *ref;
	const uint32_t *trace;
	int trace_w, trace_h;
	uint32_t trace_serial;
	int checker_w, checker_h;
	uint32_t checker[2], stage;
	int look;
	uint32_t tone[TONE_ARGB];
	const struct icons *icons;
};

void scene_tones(const struct theme *t, uint32_t *tone);
void scene_init(struct scene *sc);
void scene_free(struct scene *sc);
int scene_build(struct scene *sc, struct app *a);

#endif
