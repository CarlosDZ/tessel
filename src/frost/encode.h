#ifndef TESSEL_FROST_ENCODE_H
#define TESSEL_FROST_ENCODE_H

#include <stddef.h>

#include "scene.h"
#include "view.h"

#define ENC_POOL 15000
#define ENC_PART 96000
#define ENC_BACK (SCENE_LAYERS + 1)
#define ENC_ICON_COLS 16

struct buf {
	char *p;
	size_t n, cap;
	int failed;
};

struct enc {
	int cols, rows;
	struct sc_cell *grid;
	size_t cap_grid;
	char *layer[SCENE_LAYERS];
	size_t len[SCENE_LAYERS];
	int pool[SCENE_LAYERS];
	struct rect box[SCENE_LAYERS];
	struct view canvas, preview;
	int fresh, attr, look;
	uint32_t ink[2], back;
	int checker_w, checker_h;
	uint32_t checker[2];
	uint32_t ref_serial, trace_serial;
	const struct icons *icons;
	int icon_px;
	uint32_t icon_ink[SCENE_ICON_TONES];
};

void buf_free(struct buf *b);
void enc_init(struct enc *e);
void enc_free(struct enc *e);
void enc_start(struct buf *b);
void enc_stop(struct buf *b);
void enc_ask_cell(struct buf *b);
void enc_reset(struct enc *e);
int enc_frame(struct enc *e, const struct scene *sc, const struct doc *d,
              const struct theme *other, struct buf *b);

#endif
