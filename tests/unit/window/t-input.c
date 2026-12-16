#include <SDL3/SDL.h>

#include "input.c"
#include "test.h"

static int key_is(SDL_Keycode base, SDL_Keycode shifted, SDL_Keymod m,
                  uint32_t code, unsigned mods) {
	struct key k = {0, 0};

	return input_key(base, shifted, m, &k) == 1 && k.code == code &&
	       k.mods == mods;
}

static int no_key(SDL_Keycode base, SDL_Keycode shifted, SDL_Keymod m) {
	struct key k = {0, 0};

	return input_key(base, shifted, m, &k) == 0;
}

static void test_keys(void) {
	CHECK(key_is(SDLK_ESCAPE, SDLK_ESCAPE, 0, KEY_ESC, 0), "escape");
	CHECK(key_is(SDLK_KP_ENTER, SDLK_KP_ENTER, 0, KEY_ENTER, 0),
	      "the enter of the keypad is enter");
	CHECK(key_is(SDLK_TAB, SDLK_TAB, SDL_KMOD_LSHIFT, KEY_TAB, KEY_SHIFT),
	      "shift and tab keep the shift");
	CHECK(key_is(SDLK_F5, SDLK_F5, 0, KEY_F1 + 4, 0), "f5");
	CHECK(key_is(SDLK_LEFT, SDLK_LEFT, SDL_KMOD_LCTRL, KEY_LEFT, KEY_CTRL),
	      "ctrl and left");
	CHECK(key_is(SDLK_S, SDLK_S, SDL_KMOD_LCTRL, 's', KEY_CTRL), "ctrl and s");
	CHECK(key_is(SDLK_Z, 'Z', SDL_KMOD_LCTRL | SDL_KMOD_LSHIFT, 'Z', KEY_CTRL),
	      "ctrl, shift and z give a capital z, as in the terminal");
	CHECK(key_is(SDLK_1, '!', SDL_KMOD_RCTRL | SDL_KMOD_LSHIFT, '!', KEY_CTRL),
	      "ctrl, shift and 1 give the shifted key");
	CHECK(key_is(SDLK_X, SDLK_X, SDL_KMOD_LALT, 'x', KEY_ALT), "alt and x");
	CHECK(no_key(SDLK_A, SDLK_A, 0), "a letter alone comes as text");
	CHECK(no_key(SDLK_A, 'A', SDL_KMOD_LSHIFT), "and with shift too");
	CHECK(no_key(SDLK_2, '"', SDL_KMOD_LCTRL | SDL_KMOD_RALT),
	      "altgr comes as text");
	CHECK(no_key(SDLK_2, '"', SDL_KMOD_MODE), "and as the mode key too");
	CHECK(no_key(SDLK_LCTRL, SDLK_LCTRL, SDL_KMOD_LCTRL),
	      "a modifier alone is no key");
}

static void test_mods(void) {
	CHECK(input_mods(SDL_KMOD_LCTRL | SDL_KMOD_RSHIFT) ==
	          (KEY_CTRL | KEY_SHIFT),
	      "either side of a modifier counts");
	CHECK(input_mods(SDL_KMOD_NUM | SDL_KMOD_CAPS) == 0,
	      "the locks are no modifiers");
}

static void test_buttons(void) {
	CHECK(input_button(SDL_BUTTON_LEFT) == 0, "left is the first color");
	CHECK(input_button(SDL_BUTTON_RIGHT) == 1, "right is the second");
	CHECK(input_button(SDL_BUTTON_MIDDLE) == 2, "middle pans");
	CHECK(input_button(SDL_BUTTON_X1) == -1, "the side buttons do nothing");
}

static int pen_is(SDL_PenInputFlags state, int button, int eraser) {
	int e = -1;

	return input_pen(state | SDL_PEN_INPUT_IN_PROXIMITY, &e) == button &&
	       e == eraser;
}

static void test_pen(void) {
	CHECK(pen_is(0, -1, 0), "a pen in the air holds nothing");
	CHECK(pen_is(SDL_PEN_INPUT_DOWN, 0, 0), "its tip is the first color");
	CHECK(pen_is(SDL_PEN_INPUT_BUTTON_1, 1, 0) &&
	          pen_is(SDL_PEN_INPUT_BUTTON_1 | SDL_PEN_INPUT_DOWN, 1, 0),
	      "its first button is the second color, touching or not");
	CHECK(pen_is(SDL_PEN_INPUT_BUTTON_2, 2, 0), "its second button pans");
	CHECK(pen_is(SDL_PEN_INPUT_ERASER_TIP, -1, 1),
	      "the eraser end in the air holds nothing");
	CHECK(pen_is(SDL_PEN_INPUT_ERASER_TIP | SDL_PEN_INPUT_DOWN, 0, 1),
	      "and touching, erases");
	CHECK(pen_is(SDL_PEN_INPUT_ERASER_TIP | SDL_PEN_INPUT_BUTTON_2, 0, 1),
	      "as when windows gives the eraser as the second button");
	CHECK(pen_is(SDL_PEN_INPUT_ERASER_TIP | SDL_PEN_INPUT_BUTTON_1, -1, 1),
	      "the eraser end has no buttons");
}

static void test_text(void) {
	uint32_t cp[4];

	CHECK(input_text("a\xc3\xb1\xe2\x82\xac", cp, 4) == 3 && cp[0] == 'a' &&
	          cp[1] == 0xf1 && cp[2] == 0x20ac,
	      "text in utf-8 gives its code points");
	CHECK(input_text("a\tb\n", cp, 4) == 2 && cp[1] == 'b',
	      "control characters are dropped");
	CHECK(input_text("abcdef", cp, 4) == 4, "no more than room");
}

int main(void) {
	test_keys();
	test_mods();
	test_buttons();
	test_pen();
	test_text();
	return test_summary();
}
