#ifndef TESSEL_COMP_H
#define TESSEL_COMP_H

#include <stdint.h>
#include <tundra/draw.h>

#include "scene.h"

#define COMP_DIRTY 32
#define COMP_DRAWS 12
#define COMP_IMAGES SCENE_IMAGES

struct comp_draw {
	int image, fade;
	struct rect clip, dest;
};

struct comp {
	int w, h, cw, ch, cols, rows;
	uint32_t *under, *over;
	struct tdraw_canvas *cu, *co;
	struct tdraw_font *font, *bold;
	int font_h;
	const struct icons *icons;
	uint32_t tone[TONE_ARGB];
	struct sc_cell *cell;
	size_t cap_cell;
	struct sc_shape s[SCENE_SHAPES];
	struct sc_layer l[SCENE_LAYERS];
	uint8_t on_top[SCENE_SHAPES];
	int ns, nl;
	int fresh;
	struct rect dirty[COMP_DIRTY];
	int ndirty;
	struct comp_draw draw[COMP_DRAWS];
	int ndraw;
};

void comp_init(struct comp *p);
void comp_free(struct comp *p);
void comp_fonts(struct comp *p, struct tdraw_font *font,
                struct tdraw_font *bold);
int comp_frame(struct comp *p, const struct scene *sc, int w, int h,
               const uint32_t *tone, const int img[COMP_IMAGES][2]);
uint32_t comp_premul(uint32_t argb);

#endif
