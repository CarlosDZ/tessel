#include "icons.h"
#include "app.h"

static const struct {
	int act;
	uint32_t cp;
} icons[] = {
    {ACT_NEW, 0xF0752},          {ACT_OPEN, 0xF0770},
    {ACT_SAVE, 0xF0193},         {ACT_SAVE_AS, 0xF0CFB},
    {ACT_EXPORT, 0xF0207},       {ACT_QUIT, 0xF0206},
    {ACT_UNDO, 0xF054C},         {ACT_REDO, 0xF044E},
    {ACT_CUT, 0xF0190},          {ACT_COPY, 0xF018F},
    {ACT_PASTE, 0xF0192},        {ACT_CLEAR, 0xF01B4},
    {ACT_SELECT_ALL, 0xF0486},   {ACT_SELECT_NONE, 0xF0488},
    {ACT_FLIP_H, 0xF10E7},       {ACT_FLIP_V, 0xF10E8},
    {ACT_ROTATE_CW, 0xF0467},    {ACT_ROTATE_CCW, 0xF0465},
    {ACT_SETTINGS, 0xF0493},     {ACT_ZOOM_IN, 0xF034B},
    {ACT_ZOOM_OUT, 0xF034A},     {ACT_ZOOM_FIT, 0xF18F4},
    {ACT_ZOOM_ONE, 0xF03A4},     {ACT_GRID, 0xF02C1},
    {ACT_TILE_MODE, 0xF0570},    {ACT_THEME_VIEW, 0xF050E},
    {ACT_THEME_BACK, 0xF03D8},   {ACT_LAYER_NEW, 0xF0E4D},
    {ACT_LAYER_DUP, 0xF0191},    {ACT_LAYER_DEL, 0xF0E4C},
    {ACT_LAYER_UP, 0xF005D},     {ACT_LAYER_DOWN, 0xF0045},
    {ACT_LAYER_MERGE, 0xF0792},  {ACT_LAYER_HIDE, 0xF0209},
    {ACT_LAYER_LOCK, 0xF033E},   {ACT_LAYER_RENAME, 0xF0455},
    {ACT_ANIM_NEW, 0xF0230},     {ACT_ANIM_DUP, 0xF0191},
    {ACT_ANIM_DEL, 0xF01B4},     {ACT_ANIM_UP, 0xF005D},
    {ACT_ANIM_DOWN, 0xF0045},    {ACT_ANIM_RENAME, 0xF0455},
    {ACT_ANIM_LOOP, 0xF0456},    {ACT_FRAME_NEW, 0xF0416},
    {ACT_FRAME_DUP, 0xF0191},    {ACT_FRAME_DEL, 0xF01B4},
    {ACT_FRAME_LEFT, 0xF0731},   {ACT_FRAME_RIGHT, 0xF0734},
    {ACT_FRAME_TIME, 0xF051B},   {ACT_FRAME_PREV, 0xF04AE},
    {ACT_FRAME_NEXT, 0xF04AD},   {ACT_PLAY, 0xF040A},
    {ACT_FRAME_COLORS, 0xF08B5}, {ACT_CYCLE, 0xF006A},
    {ACT_KEYS, 0xF030C},         {ACT_ABOUT, 0xF02FC},
    {ACT_TOOL_PENCIL, 0xF03EB},  {ACT_TOOL_ERASER, 0xF01FE},
    {ACT_TOOL_LINE, 0xF055E},    {ACT_TOOL_RECT, 0xF0763},
    {ACT_TOOL_ELLIPSE, 0xF0EA1}, {ACT_TOOL_FILL, 0xF0266},
    {ACT_TOOL_PICK, 0xF020A},    {ACT_TOOL_REPLACE, 0xF06D4},
    {ACT_TOOL_SELECT, 0xF0489},  {ACT_TOOL_WAND, 0xF0068},
    {ACT_TOOL_DITHER, 0xF013A},  {ACT_TOOL_SHADE, 0xF06A0},
    {ACT_SIZE_DOWN, 0xF0374},    {ACT_SIZE_UP, 0xF0415},
    {ACT_SWAP_COLORS, 0xF04E1},  {ACT_PIXEL_PERFECT, 0xF0A15},
    {ACT_SYM_X, 0xF0A0E},        {ACT_SYM_Y, 0xF0A0F},
    {ACT_FILLED, 0xF0764},       {ACT_LEFT, 0xF004D},
    {ACT_DOWN, 0xF0045},         {ACT_UP, 0xF005D},
    {ACT_RIGHT, 0xF0054},        {ACT_PEN_DOWN, 0xF0CB6},
    {ACT_PEN_UP, 0xF12B7},       {ACT_PAINT, 0xF00E3},
    {ACT_ERASE, 0xF0642},        {ACT_VISUAL, 0xF0A6D},
    {ACT_PUT, 0xF0192},          {ACT_COLOR_ADD, 0xF0704},
    {ACT_RAMP_NEW, 0xF174A},     {ACT_RAMP_DEL, 0xF01B4},
    {ACT_RAMP_RENAME, 0xF0455},  {ACT_LAYOUT_DONE, 0xF012C},
    {ACT_REF_ADD, 0xF087C},      {ACT_REF_DEL, 0xF1419},
    {ACT_REF_PREV, 0xF0141},     {ACT_REF_NEXT, 0xF0142},
    {ACT_REF_FIT, 0xF18F4},      {ACT_REF_PICK, 0xF020A},
    {ACT_TRACE, 0xF0F58},
};

static const uint32_t groups[TG_COUNT] = {
    0xF03EB, 0xF01FE, 0xF0763, 0xF0266, 0xF020A, 0xF0489,
};

uint32_t icon_act(int act) {
	for (unsigned i = 0; i < sizeof(icons) / sizeof(icons[0]); i++)
		if (icons[i].act == act)
			return icons[i].cp;
	return '?';
}

uint32_t icon_group(int group) {
	return group >= 0 && group < TG_COUNT ? groups[group] : '?';
}
