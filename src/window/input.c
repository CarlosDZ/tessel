#include "input.h"

#include "keys.h"

unsigned input_mods(SDL_Keymod m) {
	return (m & SDL_KMOD_CTRL ? KEY_CTRL : 0) |
	       (m & SDL_KMOD_ALT ? KEY_ALT : 0) |
	       (m & SDL_KMOD_SHIFT ? KEY_SHIFT : 0);
}

static uint32_t input_special(SDL_Keycode k) {
	static const struct {
		SDL_Keycode sdl;
		uint32_t key;
	} map[] = {
	    {SDLK_ESCAPE, KEY_ESC},
	    {SDLK_RETURN, KEY_ENTER},
	    {SDLK_KP_ENTER, KEY_ENTER},
	    {SDLK_TAB, KEY_TAB},
	    {SDLK_BACKSPACE, KEY_BACKSPACE},
	    {SDLK_DELETE, KEY_DELETE},
	    {SDLK_INSERT, KEY_INSERT},
	    {SDLK_HOME, KEY_HOME},
	    {SDLK_END, KEY_END},
	    {SDLK_PAGEUP, KEY_PGUP},
	    {SDLK_PAGEDOWN, KEY_PGDN},
	    {SDLK_UP, KEY_UP},
	    {SDLK_DOWN, KEY_DOWN},
	    {SDLK_LEFT, KEY_LEFT},
	    {SDLK_RIGHT, KEY_RIGHT},
	};

	for (size_t i = 0; i < sizeof(map) / sizeof(map[0]); i++)
		if (map[i].sdl == k)
			return map[i].key;
	if (k >= SDLK_F1 && k <= SDLK_F12)
		return KEY_F1 + (uint32_t)(k - SDLK_F1);
	return 0;
}

static int input_altgr(SDL_Keymod m) {
	return (m & SDL_KMOD_MODE) || ((m & SDL_KMOD_RALT) && (m & SDL_KMOD_LCTRL));
}

int input_key(SDL_Keycode base, SDL_Keycode shifted, SDL_Keymod m,
              struct key *out) {
	uint32_t special = input_special(base);
	unsigned mods = input_mods(m);

	if (special) {
		*out = (struct key){special, mods};
		return 1;
	}
	if (!(mods & (KEY_CTRL | KEY_ALT)) || input_altgr(m) ||
	    (base & SDLK_SCANCODE_MASK) || base < 0x20 || base == 0x7f ||
	    base >= 0x110000)
		return 0;
	if ((mods & KEY_SHIFT) && shifted && !(shifted & SDLK_SCANCODE_MASK) &&
	    shifted != base && shifted < 0x110000) {
		base = shifted;
		mods &= ~KEY_SHIFT;
	}
	if ((mods & KEY_SHIFT) && base >= 'a' && base <= 'z') {
		base -= 'a' - 'A';
		mods &= ~KEY_SHIFT;
	}
	*out = (struct key){(uint32_t)base, mods};
	return 1;
}

int input_button(Uint8 b) {
	switch (b) {
	case SDL_BUTTON_LEFT:
		return 0;
	case SDL_BUTTON_RIGHT:
		return 1;
	case SDL_BUTTON_MIDDLE:
		return 2;
	default:
		return -1;
	}
}

int input_pen(SDL_PenInputFlags state, int *eraser) {
	*eraser = (state & SDL_PEN_INPUT_ERASER_TIP) != 0;
	if (*eraser)
		return state & (SDL_PEN_INPUT_DOWN | SDL_PEN_INPUT_BUTTON_2) ? 0 : -1;
	if (state & SDL_PEN_INPUT_BUTTON_1)
		return 1;
	if (state & SDL_PEN_INPUT_BUTTON_2)
		return 2;
	return state & SDL_PEN_INPUT_DOWN ? 0 : -1;
}

size_t input_text(const char *utf8, uint32_t *cp, size_t max) {
	size_t n = 0, len = SDL_strlen(utf8);

	while (len && n < max) {
		Uint32 c = SDL_StepUTF8(&utf8, &len);

		if (c >= 0x20 && c != 0x7f && c != SDL_INVALID_UNICODE_CODEPOINT)
			cp[n++] = c;
	}
	return n;
}
