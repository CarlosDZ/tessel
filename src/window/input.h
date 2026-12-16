#ifndef TESSEL_WINDOW_INPUT_H
#define TESSEL_WINDOW_INPUT_H

#include <SDL3/SDL.h>
#include <stddef.h>
#include <stdint.h>

#include "app.h"

unsigned input_mods(SDL_Keymod m);
int input_key(SDL_Keycode base, SDL_Keycode shifted, SDL_Keymod m,
              struct key *out);
int input_button(Uint8 b);
int input_pen(SDL_PenInputFlags state, int *eraser);
size_t input_text(const char *utf8, uint32_t *cp, size_t max);

#endif
