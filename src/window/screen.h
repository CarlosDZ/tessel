#ifndef TESSEL_WINDOW_SCREEN_H
#define TESSEL_WINDOW_SCREEN_H

#include <SDL3/SDL.h>
#include <stdint.h>

#include "compose.h"
#include "scene.h"
#include "view.h"

struct screen_image {
	SDL_Texture *t;
	int w, h;
	uint32_t lut[TTOAP_PALETTE_MAX];
	uint32_t key[2];
};

struct screen {
	SDL_Renderer *ren;
	SDL_Texture *under, *over;
	int w, h;
	struct comp comp;
	struct view canvas, preview;
	struct screen_image img[COMP_IMAGES];
	uint32_t *argb;
	size_t cap;
	int stale;
	unsigned long frames;
};

void screen_init(struct screen *s, SDL_Renderer *ren);
void screen_free(struct screen *s);
void screen_stale(struct screen *s);
int screen_frame(struct screen *s, const struct scene *sc, const struct app *a);

#endif
