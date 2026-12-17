#include <stdlib.h>
#include <string.h>
#include <tundra/toa.h>

#include "app.h"
#include "icons.h"

static const char *const icon_names[ICON_COUNT] = {
    "about",    "add",        "anim-new",    "brush",      "check",
    "clear",    "clock",      "colors",      "copy",       "cut",
    "cycle",    "delete",     "dither",      "down",       "ellipse",
    "eraser",   "export",     "eye",         "eye-off",    "fill",
    "filled",   "flip-h",     "flip-v",      "frame-new",  "grid",
    "keys",     "left",       "line",        "lock",       "lock-open",
    "loop",     "merge",      "minus",       "mirror-x",   "mirror-y",
    "new",      "next",       "open",        "paste",      "pause",
    "pen-down", "pen-up",     "pencil",      "pick",       "pixel-perfect",
    "play",     "plus",       "prev",        "quit",       "redo",
    "ref-add",  "ref-next",   "ref-prev",    "rename",     "replace",
    "right",    "rotate-ccw", "rotate-cw",   "save",       "save-as",
    "select",   "select-all", "select-none", "settings",   "shade",
    "square",   "swap",       "theme-back",  "theme-view", "tile",
    "trace",    "undo",       "up",          "visual",     "wand",
    "zoom-fit", "zoom-in",    "zoom-one",    "zoom-out",
};

static const struct {
	int act, icon;
} icon_acts[] = {
    {ACT_NEW, ICON_NEW},
    {ACT_OPEN, ICON_OPEN},
    {ACT_SAVE, ICON_SAVE},
    {ACT_SAVE_AS, ICON_SAVE_AS},
    {ACT_EXPORT, ICON_EXPORT},
    {ACT_QUIT, ICON_QUIT},
    {ACT_UNDO, ICON_UNDO},
    {ACT_REDO, ICON_REDO},
    {ACT_CUT, ICON_CUT},
    {ACT_COPY, ICON_COPY},
    {ACT_PASTE, ICON_PASTE},
    {ACT_CLEAR, ICON_CLEAR},
    {ACT_SELECT_ALL, ICON_SELECT_ALL},
    {ACT_SELECT_NONE, ICON_SELECT_NONE},
    {ACT_FLIP_H, ICON_FLIP_H},
    {ACT_FLIP_V, ICON_FLIP_V},
    {ACT_ROTATE_CW, ICON_ROTATE_CW},
    {ACT_ROTATE_CCW, ICON_ROTATE_CCW},
    {ACT_SETTINGS, ICON_SETTINGS},
    {ACT_ZOOM_IN, ICON_ZOOM_IN},
    {ACT_ZOOM_OUT, ICON_ZOOM_OUT},
    {ACT_ZOOM_FIT, ICON_ZOOM_FIT},
    {ACT_ZOOM_ONE, ICON_ZOOM_ONE},
    {ACT_GRID, ICON_GRID},
    {ACT_TILE_MODE, ICON_TILE},
    {ACT_THEME_VIEW, ICON_THEME_VIEW},
    {ACT_THEME_BACK, ICON_THEME_BACK},
    {ACT_UNDER_CHECKER, ICON_DITHER},
    {ACT_UNDER_TUNDRA, ICON_FILLED},
    {ACT_UNDER_COLOR, ICON_COLORS},
    {ACT_LAYER_NEW, ICON_ADD},
    {ACT_LAYER_DUP, ICON_COPY},
    {ACT_LAYER_DEL, ICON_DELETE},
    {ACT_LAYER_UP, ICON_UP},
    {ACT_LAYER_DOWN, ICON_DOWN},
    {ACT_LAYER_MERGE, ICON_MERGE},
    {ACT_LAYER_HIDE, ICON_EYE_OFF},
    {ACT_LAYER_LOCK, ICON_LOCK},
    {ACT_LAYER_RENAME, ICON_RENAME},
    {ACT_ANIM_NEW, ICON_ANIM_NEW},
    {ACT_ANIM_DUP, ICON_COPY},
    {ACT_ANIM_DEL, ICON_DELETE},
    {ACT_ANIM_UP, ICON_UP},
    {ACT_ANIM_DOWN, ICON_DOWN},
    {ACT_ANIM_RENAME, ICON_RENAME},
    {ACT_ANIM_LOOP, ICON_LOOP},
    {ACT_FRAME_NEW, ICON_FRAME_NEW},
    {ACT_FRAME_DUP, ICON_COPY},
    {ACT_FRAME_DEL, ICON_DELETE},
    {ACT_FRAME_LEFT, ICON_LEFT},
    {ACT_FRAME_RIGHT, ICON_RIGHT},
    {ACT_FRAME_TIME, ICON_CLOCK},
    {ACT_FRAME_PREV, ICON_PREV},
    {ACT_FRAME_NEXT, ICON_NEXT},
    {ACT_PLAY, ICON_PLAY},
    {ACT_FRAME_COLORS, ICON_COLORS},
    {ACT_CYCLE, ICON_CYCLE},
    {ACT_KEYS, ICON_KEYS},
    {ACT_ABOUT, ICON_ABOUT},
    {ACT_TOOL_PENCIL, ICON_PENCIL},
    {ACT_TOOL_ERASER, ICON_ERASER},
    {ACT_TOOL_LINE, ICON_LINE},
    {ACT_TOOL_RECT, ICON_SQUARE},
    {ACT_TOOL_ELLIPSE, ICON_ELLIPSE},
    {ACT_TOOL_FILL, ICON_FILL},
    {ACT_TOOL_PICK, ICON_PICK},
    {ACT_TOOL_REPLACE, ICON_REPLACE},
    {ACT_TOOL_SELECT, ICON_SELECT},
    {ACT_TOOL_WAND, ICON_WAND},
    {ACT_TOOL_DITHER, ICON_DITHER},
    {ACT_TOOL_SHADE, ICON_SHADE},
    {ACT_SIZE_DOWN, ICON_MINUS},
    {ACT_SIZE_UP, ICON_PLUS},
    {ACT_SWAP_COLORS, ICON_SWAP},
    {ACT_PIXEL_PERFECT, ICON_PIXEL_PERFECT},
    {ACT_SYM_X, ICON_MIRROR_X},
    {ACT_SYM_Y, ICON_MIRROR_Y},
    {ACT_FILLED, ICON_FILLED},
    {ACT_LEFT, ICON_LEFT},
    {ACT_DOWN, ICON_DOWN},
    {ACT_UP, ICON_UP},
    {ACT_RIGHT, ICON_RIGHT},
    {ACT_PEN_DOWN, ICON_PEN_DOWN},
    {ACT_PEN_UP, ICON_PEN_UP},
    {ACT_PAINT, ICON_BRUSH},
    {ACT_ERASE, ICON_ERASER},
    {ACT_VISUAL, ICON_VISUAL},
    {ACT_PUT, ICON_PASTE},
    {ACT_COLOR_ADD, ICON_ADD},
    {ACT_RAMP_NEW, ICON_ADD},
    {ACT_RAMP_DEL, ICON_DELETE},
    {ACT_RAMP_RENAME, ICON_RENAME},
    {ACT_LAYOUT_DONE, ICON_CHECK},
    {ACT_REF_ADD, ICON_REF_ADD},
    {ACT_REF_DEL, ICON_DELETE},
    {ACT_REF_PREV, ICON_REF_PREV},
    {ACT_REF_NEXT, ICON_REF_NEXT},
    {ACT_REF_FIT, ICON_ZOOM_FIT},
    {ACT_REF_PICK, ICON_PICK},
    {ACT_TRACE, ICON_TRACE},
};

static const int icon_groups[TG_COUNT] = {
    ICON_PENCIL, ICON_ERASER, ICON_SQUARE, ICON_FILL, ICON_PICK, ICON_SELECT,
};

const char *icon_name(int icon) {
	return icon >= 0 && icon < ICON_COUNT ? icon_names[icon] : NULL;
}

int icon_act(int act) {
	for (size_t i = 0; i < sizeof(icon_acts) / sizeof(icon_acts[0]); i++)
		if (icon_acts[i].act == act)
			return icon_acts[i].icon;
	return ICON_ABOUT;
}

int icon_group(int group) {
	return group >= 0 && group < TG_COUNT ? icon_groups[group] : ICON_ABOUT;
}

static void *icons_no_png(void *ctx, const char *path, size_t *len) {
	(void)ctx;
	(void)path;
	*len = 0;
	return NULL;
}

static int icons_mask(uint8_t *mask, const struct ttoa *t) {
	size_t n = (size_t)t->width * (size_t)t->height;
	uint8_t *idx = malloc(n ? n : 1);
	int ox = (t->width - ICON_PX) / 2, oy = (t->height - ICON_PX) / 2;

	if (!idx)
		return -1;
	ttoa_paint(t, t->map, idx);
	memset(mask, 0, ICON_PX * ICON_PX);
	for (int y = 0; y < ICON_PX; y++)
		for (int x = 0; x < ICON_PX; x++) {
			int sx = x + ox, sy = y + oy;
			uint8_t e;

			if (sx < 0 || sy < 0 || sx >= t->width || sy >= t->height)
				continue;
			e = idx[(size_t)sy * (size_t)t->width + (size_t)sx];
			mask[y * ICON_PX + x] = e && t->palette[e].alpha;
		}
	free(idx);
	return 0;
}

int icons_set(struct icons *ic, int icon, const void *buf, size_t len) {
	struct ttoa t;
	void *toa = NULL;
	size_t n = 0;
	char err[TTOA_ERR_MAX];
	int rc;

	if (icon < 0 || icon >= ICON_COUNT || !buf || !len)
		return -2;
	if (!(toa = malloc(len)))
		return -1;
	memcpy(toa, buf, len);
	n = len;
	if (ttoa_open(toa, n, &t) < 0) {
		free(toa);
		toa = NULL;
		if (ttoa_compile(buf, len, icons_no_png, NULL, &toa, &n, err) < 0 ||
		    ttoa_open(toa, n, &t) < 0) {
			free(toa);
			return -2;
		}
	}
	rc = icons_mask(ic->mask[icon], &t);
	free(toa);
	return rc;
}

int icons_init(struct icons *ic) {
	memset(ic, 0, sizeof(*ic));
	for (int i = 0; i < ICON_COUNT; i++) {
		int k = 0, rc;

		while (k < icon_nsrcs && strcmp(icon_srcs[k].name, icon_names[i]))
			k++;
		if (k == icon_nsrcs)
			return -2;
		rc = icons_set(ic, i, icon_srcs[k].src, strlen(icon_srcs[k].src));
		if (rc < 0)
			return rc;
	}
	return 0;
}

int icons_px(int room) {
	if (room >= ICON_PX)
		return room / ICON_PX * ICON_PX < ICON_SCALED_MAX
		           ? room / ICON_PX * ICON_PX
		           : ICON_SCALED_MAX;
	if (room >= ICON_PX / 2)
		return ICON_PX / 2;
	return room > 0 ? room : 1;
}

void icons_scale(const struct icons *ic, int icon, int px, uint8_t *out) {
	const uint8_t *m = ic->mask[icon];

	for (int y = 0; y < px; y++)
		for (int x = 0; x < px; x++) {
			uint8_t v;

			if (px == ICON_PX / 2) {
				const uint8_t *s = m + 2 * y * ICON_PX + 2 * x;

				v = s[0] + s[1] + s[ICON_PX] + s[ICON_PX + 1] >= 2;
			} else if (px >= ICON_PX) {
				int k = px / ICON_PX;

				v = x < k * ICON_PX && y < k * ICON_PX
				        ? m[y / k * ICON_PX + x / k]
				        : 0;
			} else {
				v = m[(y * ICON_PX + ICON_PX / 2) / px * ICON_PX +
				      (x * ICON_PX + ICON_PX / 2) / px];
			}
			out[y * px + x] = v;
		}
}
