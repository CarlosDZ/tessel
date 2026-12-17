#ifndef TESSEL_APP_H
#define TESSEL_APP_H

#include <stddef.h>
#include <stdint.h>

#include "keys.h"
#include "layout.h"
#include "refs.h"
#include "settings.h"
#include "text.h"
#include "theme.h"
#include "tool.h"

#define APP_PATH 4096
#define APP_ZOOM_MAX 64
#define APP_FIELDS 4
#define APP_POOL 16384
#define APP_ARG 96
#define APP_NEW 32

enum req {
	REQ_NONE,
	REQ_OPEN,
	REQ_SAVE,
	REQ_SAVE_AS,
	REQ_EXPORT,
	REQ_REF_ADD,
	REQ_QUIT,
	REQ_THEME,
	REQ_SETTINGS
};

enum dialog {
	DLG_NONE,
	DLG_NEW,
	DLG_RENAME,
	DLG_TIME,
	DLG_CYCLE,
	DLG_EXPORT,
	DLG_IMPORT,
	DLG_DISCARD,
	DLG_SETTINGS,
	DLG_KEYS,
	DLG_ABOUT,
	DLG_TEMPLATE
};

enum rename_of { RENAME_LAYER, RENAME_ANIM, RENAME_RAMP, RENAME_WS };

enum page {
	PAGE_GENERAL,
	PAGE_PEN,
	PAGE_INTERFACE,
	PAGE_TEMPLATES,
	PAGE_KEYS,
	PAGE_COUNT
};

enum prop {
	PROP_SIZE,
	PROP_BRUSH,
	PROP_ANGLE,
	PROP_PATTERN,
	PROP_DENSITY,
	PROP_RAMP,
	PROP_RED,
	PROP_GREEN,
	PROP_BLUE,
	PROP_ALPHA,
	PROP_LANG,
	PROP_BUTTONS,
	PROP_PRESSURE_SIZE,
	PROP_PRESSURE_DENSITY,
	PROP_TILT,
	PROP_TEMPLATE_SCALE,
	PROP_DIR,
	PROP_EXPORT_KIND,
	PROP_EXPORT_ALL,
	PROP_TRACE,
	PROP_COUNT
};

enum tool_group {
	TG_PEN,
	TG_ERASER,
	TG_SHAPE,
	TG_FILL,
	TG_PICK,
	TG_SELECT,
	TG_COUNT
};

enum menu {
	MENU_FILE,
	MENU_EDIT,
	MENU_VIEW,
	MENU_LAYER,
	MENU_ANIM,
	MENU_HELP,
	MENU_COUNT
};

enum pev_kind { PEV_DOWN, PEV_MOVE, PEV_UP, PEV_WHEEL, PEV_LEAVE };

struct pev {
	int kind;
	int x, y;
	int button;
	unsigned mods;
	int wheel;
	unsigned axes;
	int pressure, tilt_x, tilt_y;
	int eraser;
};

enum item_kind {
	IT_AREA,
	IT_LABEL,
	IT_MENU,
	IT_ENTRY,
	IT_WS,
	IT_SEP,
	IT_BUTTON,
	IT_TAB,
	IT_TOOL,
	IT_VARIANT,
	IT_SLIDER,
	IT_CHOICE,
	IT_CHECK,
	IT_SWATCH,
	IT_THEME,
	IT_LAYER,
	IT_EYE,
	IT_LOCK,
	IT_ANIM,
	IT_RAMP,
	IT_FRAME,
	IT_CANVAS,
	IT_PREVIEW,
	IT_EDGE,
	IT_FIELD,
	IT_PAGE,
	IT_WSROW,
	IT_KEYROW,
	IT_CMD,
	IT_DROP,
	IT_REF,
	IT_TEMPLATE
};

enum cmd {
	CMD_OK,
	CMD_CANCEL,
	CMD_DISCARD,
	CMD_WS_NEW,
	CMD_WS_DUP,
	CMD_WS_RENAME,
	CMD_WS_DEL,
	CMD_WS_EDIT,
	CMD_KEYS_RESET,
	CMD_KEYS_NONE,
	CMD_TEMPLATE_SAVE,
	CMD_TEMPLATE_NEW,
	CMD_TEMPLATE_EDIT,
	CMD_TEMPLATE_DEL
};

enum area {
	AREA_MENU,
	AREA_BAR,
	AREA_STATUS,
	AREA_PANEL,
	AREA_POPUP,
	AREA_DIALOG,
	AREA_BANNER
};

#define IT_ON 1
#define IT_OFF 2
#define IT_HOT 4
#define IT_ICON 8
#define IT_NAME 16

struct item {
	struct rect r;
	int kind, flags;
	int text, act, a, b;
	const char *str;
	uint32_t argb;
};

enum look { LOOK_ARROW, LOOK_CROSS, LOOK_MOVE };

enum drag {
	DRAG_NONE,
	DRAG_STROKE,
	DRAG_PAN,
	DRAG_TAB,
	DRAG_EDGE,
	DRAG_SLIDER,
	DRAG_FRAME,
	DRAG_REF
};

struct field {
	char s[DOC_LABEL + 1];
	int len;
	int numeric;
};

struct app {
	struct doc *doc;
	struct ed ed;
	struct settings set;
	struct text text;
	const struct theme *theme;
	struct theme *other;
	char path[APP_PATH];
	char from[APP_PATH];
	uint32_t saved;
	struct image *img;
	char img_from[APP_PATH];
	int exp_kind, exp_all, exp_scale, exp_cols;

	struct refs refs;
	int ref, ref_zoom, ref_x, ref_y, ref_pick;
	char trace[APP_PATH];
	int trace_alpha;
	uint32_t *trace_px;
	int trace_w, trace_h;
	uint32_t trace_serial, trace_src;

	int cols, rows, cw, ch;
	struct place place;
	int edit;
	int zoom, ox, oy, fit;
	int lo, hi;
	int frame_colors;
	int playing;
	uint64_t now, start;
	int group_tool[TG_COUNT];
	int scroll, seen;
	int pscroll[PANEL_COUNT], pover[PANEL_COUNT];

	struct keyseq seq;
	int cx, cy, cursor, pen, visual, vx, vy;

	int menu, popup;
	int dlg, back, page, target, focus, nfields, dir, ramp, pending;
	struct field field[APP_FIELDS];
	struct field keep[2];
	int tsel, tpick;
	int capture, ncap;
	struct key cap[KEYS_SEQ];

	int drag, drag_a, drag_b, px, py;
	int hover, hx, hy;
	int forced;
	struct drop drop;

	int req;
	int dialogs;
	int msg;
	char msg_arg[3][APP_ARG];

	char (*langs)[64];
	int dscroll;

	struct item *it;
	int nit, capit, idlg, imenu;
	char pool[APP_POOL];
	size_t npool;
};

int app_init(struct app *a, const char *settings, size_t len);
void app_free(struct app *a);
int app_open(struct app *a, struct doc *d, const char *path);
int app_read(struct app *a, const void *buf, size_t len, const char *path,
             char *err);
int app_imports(const void *buf, size_t len);
const char *app_shown(const struct app *a);
const char *app_base(const char *path);
void app_project_name(const char *path, char *out, size_t n);
int app_new_doc(struct app *a, int w, int h);
void app_theme(struct app *a, const struct theme *t);
void app_dialogs(struct app *a, int on);
void app_theme_err(struct app *a, const char *path, const struct theme *t);
void app_view_theme(struct app *a, struct theme *t);
void app_resize(struct app *a, int cols, int rows, int cw, int ch);
int app_act(struct app *a, int act, int count);
int app_can(const struct app *a, int act);
int app_on(const struct app *a, int act);
int app_key(struct app *a, struct key k);
int app_pointer(struct app *a, const struct pev *ev);
uint64_t app_tick(struct app *a, uint64_t now);
int app_take_req(struct app *a);
void app_saved(struct app *a, const char *path);
void app_say(struct app *a, int text, const char *arg1, const char *arg2);
void app_say3(struct app *a, int text, const char *arg1, const char *arg2,
              const char *arg3);
size_t app_settings(const struct app *a, char *out, size_t n);
int app_anim(const struct app *a);
int app_preview_frame(const struct app *a);
int app_prop(const struct app *a, int prop);
int app_set_prop(struct app *a, int prop, int v);
void app_prop_range(const struct app *a, int prop, int *lo, int *hi);
int app_modified(const struct app *a);
int app_doc_at(const struct app *a, int px, int py, int *x, int *y);
struct rect app_visual(const struct app *a);
void app_zoom(struct app *a, int z, int px, int py);
const char *app_act_name(int act);
int app_tool_group(int tool);
int app_tool_act(int tool);
int app_cmd(struct app *a, int cmd);
int app_pick_theme(struct app *a, int i);
int app_dialog(struct app *a, int dlg, int target);
int app_export(struct app *a, void **out, size_t *len, char *err);
void app_export_name(const struct app *a, char *out, size_t n);
void app_export_done(struct app *a, const char *path, int rc, const char *why);
int app_look(const struct app *a);
int app_templates(const struct app *a, int group);
int app_template_size(const struct app *a, int group, int i, int *w, int *h);
int app_template(struct app *a, int group, int i);
const struct ref *app_ref_shown(const struct app *a);
const char *app_ref_path(const struct app *a);
const char *app_traced(const struct app *a);
const char *app_ref_wanted(const struct app *a);
void app_ref_file(const struct app *a, const char *path, char *out, size_t n);
int app_ref_loaded(struct app *a, const char *path, const void *buf,
                   size_t len);
int app_ref_add(struct app *a, const char *path, const void *buf, size_t len,
                char *err);
void app_ref_view(const struct app *a, const struct ref *r, struct rect box,
                  int *z, int *x, int *y);
int app_ref_pick(struct app *a, struct rect box, int px, int py);
void app_ref_zoom(struct app *a, struct rect box, int up, int px, int py);
void app_trace_sync(struct app *a);

void ui_build(struct app *a);
const struct item *ui_hit(const struct app *a, int x, int y);

#endif
