#ifndef TESSEL_ICONS_H
#define TESSEL_ICONS_H

#include <stddef.h>
#include <stdint.h>

#define ICON_PX 24
#define ICON_SCALED_MAX 192

enum icon {
	ICON_ABOUT,
	ICON_ADD,
	ICON_ANIM_NEW,
	ICON_BRUSH,
	ICON_CHECK,
	ICON_CLEAR,
	ICON_CLOCK,
	ICON_COLORS,
	ICON_COPY,
	ICON_CUT,
	ICON_CYCLE,
	ICON_DELETE,
	ICON_DITHER,
	ICON_DOWN,
	ICON_ELLIPSE,
	ICON_ERASER,
	ICON_EXPORT,
	ICON_EYE,
	ICON_EYE_OFF,
	ICON_FILL,
	ICON_FILLED,
	ICON_FLIP_H,
	ICON_FLIP_V,
	ICON_FRAME_NEW,
	ICON_GRID,
	ICON_KEYS,
	ICON_LEFT,
	ICON_LINE,
	ICON_LOCK,
	ICON_LOCK_OPEN,
	ICON_LOOP,
	ICON_MERGE,
	ICON_MINUS,
	ICON_MIRROR_X,
	ICON_MIRROR_Y,
	ICON_NEW,
	ICON_NEXT,
	ICON_OPEN,
	ICON_PASTE,
	ICON_PAUSE,
	ICON_PEN_DOWN,
	ICON_PEN_UP,
	ICON_PENCIL,
	ICON_PICK,
	ICON_PIXEL_PERFECT,
	ICON_PLAY,
	ICON_PLUS,
	ICON_PREV,
	ICON_QUIT,
	ICON_REDO,
	ICON_REF_ADD,
	ICON_REF_NEXT,
	ICON_REF_PREV,
	ICON_RENAME,
	ICON_REPLACE,
	ICON_RIGHT,
	ICON_ROTATE_CCW,
	ICON_ROTATE_CW,
	ICON_SAVE,
	ICON_SAVE_AS,
	ICON_SELECT,
	ICON_SELECT_ALL,
	ICON_SELECT_NONE,
	ICON_SETTINGS,
	ICON_SHADE,
	ICON_SQUARE,
	ICON_SWAP,
	ICON_THEME_BACK,
	ICON_THEME_VIEW,
	ICON_TILE,
	ICON_TRACE,
	ICON_UNDO,
	ICON_UP,
	ICON_VISUAL,
	ICON_WAND,
	ICON_ZOOM_FIT,
	ICON_ZOOM_IN,
	ICON_ZOOM_ONE,
	ICON_ZOOM_OUT,
	ICON_COUNT
};

struct icon_src {
	const char *name, *src;
};

extern const struct icon_src icon_srcs[];
extern const int icon_nsrcs;

struct icons {
	uint8_t mask[ICON_COUNT][ICON_PX * ICON_PX];
};

const char *icon_name(int icon);
int icon_act(int act);
int icon_group(int group);
int icons_init(struct icons *ic);
int icons_set(struct icons *ic, int icon, const void *buf, size_t len);
int icons_px(int room);
void icons_scale(const struct icons *ic, int icon, int px, uint8_t *out);

#endif
