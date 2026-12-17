#include <SDL3/SDL.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <tundra/draw.h>
#include <zlib.h>

#include "app.h"
#include "embed.h"
#include "env.h"
#include "export.h"
#include "files.h"
#include "input.h"
#include "out.h"
#include "project.h"
#include "scene.h"
#include "screen.h"
#include "tool.h"

#define RUN_NEW 32
#define RUN_FONT_PX 16
#define RUN_TER_SIZES 9
#define RUN_W 1280
#define RUN_H 720
#define RUN_MIN_W 480
#define RUN_MIN_H 320
#define RUN_TEXT 256
#define RUN_THEME_MAX (1u << 20)
#define RUN_ICON_MAX (1u << 20)

enum {
	RUN_PICK_OPEN,
	RUN_PICK_SAVE,
	RUN_PICK_THEME,
	RUN_PICK_EXPORT,
	RUN_PICK_REF
};

static struct app run_app;
static struct scene run_scene;
static struct icons run_icon_set;
static struct screen run_screen;
static SDL_Window *run_win;
static SDL_Cursor *run_cursor[LOOK_MOVE + 1];
static int run_look_now = LOOK_ARROW;
static SDL_Renderer *run_ren;
static struct tdraw_font *run_font, *run_bold;
static const int run_ter_px[RUN_TER_SIZES] = {12, 14, 16, 18, 20,
                                              22, 24, 28, 32};
static struct tdraw_font_face run_ter[2 * RUN_TER_SIZES];
static unsigned char *run_ter_data;
static struct theme *run_base;
static struct {
	float pressure, tilt_x, tilt_y, x, y;
	unsigned axes;
	int button, eraser;
} run_pen = {.button = -1};
static SDL_DialogFileFilter run_filter;
static char run_where[APP_PATH];
static char run_titled[APP_PATH + 1];
static Uint32 run_pick_event;
static int run_picking, run_cw, run_ch;
static struct run_hooks {
	void (*pick)(int kind, SDL_DialogFileCallback cb, void *k);
} const *run_hooks;

static void run_say(struct app *a, int text, const char *arg1,
                    const char *arg2) {
	const char *args[2] = {arg1, arg2};
	char msg[APP_PATH + DOC_ERR + 256];

	text_fill(msg, sizeof(msg), text_get(&a->text, text), args, 2);
	fprintf(stderr, "%s\n", msg);
#ifdef _WIN32
	SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR,
	                         text_get(&a->text, TEXT_WINDOW_TITLE), msg,
	                         run_win);
#endif
}

static char *run_settings(size_t *len) {
	char path[APP_PATH], *text = NULL;

	*len = 0;
	if (env_settings(path, sizeof(path)) < 0 ||
	    files_read(path, FILES_MAX, &text, len) != FILES_OK)
		return NULL;
	return text;
}

static void run_save_settings(struct app *a) {
	char dir[APP_PATH], path[APP_PATH];
	size_t n = 4096, k;
	char *text = NULL;

	if (env_settings_dir(dir, sizeof(dir)) < 0 ||
	    env_settings(path, sizeof(path)) < 0)
		return;
	for (;;) {
		char *t = realloc(text, n);

		if (!t) {
			free(text);
			app_say(a, TEXT_ERR_MEMORY, NULL, NULL);
			return;
		}
		text = t;
		if ((k = app_settings(a, text, n)) < n)
			break;
		n = k + 1;
	}
	if (files_mkdir(dir) < 0 || files_write(path, text, k) < 0)
		app_say(a, TEXT_ERR_SAVE, path, SDL_GetError());
	free(text);
}

static struct theme *run_theme(struct app *a) {
	struct theme *t = theme_new();
	char user[APP_PATH], *text;
	size_t len;

	if (!t)
		return NULL;
	theme_parse(t, (const char *)embed_theme,
	            (size_t)(embed_theme_end - embed_theme));
	if (!env_theme(user, sizeof(user)) &&
	    files_read(user, RUN_THEME_MAX, &text, &len) == FILES_OK) {
		if (theme_parse(t, text, len) == -2)
			app_theme_err(a, user, t);
		free(text);
	}
	return t;
}

static int run_load(struct app *a, const char *path, int start) {
	char *buf, err[DOC_ERR];
	size_t len;
	int rc;

	switch (files_read(path, FILES_MAX, &buf, &len)) {
	case FILES_OK:
		break;
	case FILES_MISSING:
		if (start) {
			snprintf(a->path, sizeof(a->path), "%s", path);
			if (app_new_doc(a, RUN_NEW, RUN_NEW) < 0) {
				run_say(a, TEXT_RUN_OPEN, path, SDL_GetError());
				return -1;
			}
			return app_dialog(a, DLG_NEW, 0);
		}
		app_say(a, TEXT_ERR_OPEN, path, SDL_GetError());
		return -1;
	default:
		if (start)
			run_say(a, TEXT_RUN_OPEN, path, SDL_GetError());
		else
			app_say(a, TEXT_ERR_OPEN, path, SDL_GetError());
		return -1;
	}
	rc = app_read(a, buf, len, path, err);
	free(buf);
	if (rc < 0 && start)
		run_say(a, TEXT_RUN_OPEN, path, err);
	else if (rc < 0)
		app_say(a, TEXT_ERR_OPEN, path, err);
	return rc < 0 ? -1 : 0;
}

static void run_save(struct app *a, const char *path) {
	char err[DOC_ERR];
	void *buf;
	size_t len;

	if (project_save(a->doc, &buf, &len, err) < 0) {
		app_say(a, TEXT_ERR_SAVE, path ? path : a->path, err);
		return;
	}
	if (files_write(path ? path : a->path, buf, len) < 0)
		app_say(a, TEXT_ERR_SAVE, path ? path : a->path, SDL_GetError());
	else
		app_saved(a, path);
	free(buf);
}

static void run_view_theme(struct app *a, const char *path) {
	struct theme *t = theme_new();
	char *text;
	size_t len;

	if (!t) {
		app_say(a, TEXT_ERR_MEMORY, NULL, NULL);
		return;
	}
	if (files_read(path, RUN_THEME_MAX, &text, &len) != FILES_OK) {
		free(t);
		app_say(a, TEXT_ERR_OPEN, path, SDL_GetError());
		return;
	}
	if (theme_parse(t, text, len) == -2)
		app_theme_err(a, path, t);
	free(text);
	app_view_theme(a, t);
}

static void SDLCALL run_picked(void *kind, const char *const *list,
                               int filter) {
	SDL_Event e;

	(void)filter;
	SDL_zero(e);
	e.type = run_pick_event;
	e.user.code = (Sint32)(intptr_t)kind;
	if (!list)
		e.user.data2 = SDL_strdup(SDL_GetError());
	else if (list[0])
		e.user.data1 = SDL_strdup(list[0]);
	SDL_PushEvent(&e);
}

static void run_pick(struct app *a, int kind) {
	void *k = (void *)(intptr_t)kind;

	if (run_picking)
		return;
	run_picking = 1;
	if (run_hooks && run_hooks->pick) {
		run_hooks->pick(kind, run_picked, k);
		return;
	}
	run_filter.name = text_get(&a->text, TEXT_WINDOW_PROJECTS);
	run_filter.pattern = "toap";
	if (!a->path[0] && a->from[0])
		app_project_name(a->from, run_where, sizeof(run_where));
	else
		snprintf(run_where, sizeof(run_where), "%s", a->path);
	switch (kind) {
	case RUN_PICK_OPEN:
		run_filter.name = text_get(&a->text, TEXT_WINDOW_OPENABLE);
		run_filter.pattern = "toap;toa;png;aseprite;ase";
		SDL_ShowOpenFileDialog(run_picked, k, run_win, &run_filter, 1, NULL,
		                       false);
		break;
	case RUN_PICK_SAVE:
		SDL_ShowSaveFileDialog(run_picked, k, run_win, &run_filter, 1,
		                       run_where[0] ? run_where : NULL);
		break;
	case RUN_PICK_REF:
		run_filter.name = text_get(&a->text, TEXT_WINDOW_IMAGES);
		run_filter.pattern = "png;jpg;jpeg";
		SDL_ShowOpenFileDialog(run_picked, k, run_win, &run_filter, 1, NULL,
		                       false);
		break;
	case RUN_PICK_EXPORT:
		run_filter.name = text_get(
		    &a->text, a->exp_kind == EXPORT_GIF   ? TEXT_WINDOW_GIF_FILES
		              : a->exp_kind == EXPORT_TOA ? TEXT_WINDOW_TOA_FILES
		                                          : TEXT_WINDOW_PNG_FILES);
		run_filter.pattern = export_ext(a->exp_kind);
		app_export_name(a, run_where, sizeof(run_where));
		SDL_ShowSaveFileDialog(run_picked, k, run_win, &run_filter, 1,
		                       run_where);
		break;
	default:
		SDL_ShowOpenFileDialog(run_picked, k, run_win, NULL, 0, NULL, false);
		break;
	}
}

static void run_save_as(struct app *a, const char *path) {
	char named[APP_PATH];
	const char *base = env_base(path);

	if (!strchr(base, '.') &&
	    snprintf(named, sizeof(named), "%s.toap", path) < (int)sizeof(named))
		path = named;
	if (strlen(path) >= APP_PATH) {
		app_say(a, TEXT_ERR_SAVE, path, SDL_GetError());
		return;
	}
	run_save(a, path);
}

static void run_export(struct app *a, const char *path) {
	char named[APP_PATH], err[DOC_ERR];
	const char *base = env_base(path);
	void *buf;
	size_t len;
	int rc;

	if (!strchr(base, '.') &&
	    snprintf(named, sizeof(named), "%s.%s", path, export_ext(a->exp_kind)) <
	        (int)sizeof(named))
		path = named;
	rc = app_export(a, &buf, &len, err);
	if (rc == 0 && files_write(path, buf, len) < 0) {
		rc = -2;
		snprintf(err, sizeof(err), "%s", SDL_GetError());
	}
	free(buf);
	app_export_done(a, path, rc, err);
}

static void run_ref_add(struct app *a, const char *path) {
	char *buf, err[DOC_ERR];
	size_t len;

	if (strlen(path) >= APP_PATH ||
	    files_read(path, FILES_MAX, &buf, &len) != FILES_OK) {
		app_say(a, TEXT_ERR_OPEN, path, SDL_GetError());
		return;
	}
	if (app_ref_add(a, path, buf, len, err) == -2)
		app_say(a, TEXT_ERR_OPEN, path, err);
	free(buf);
}

static void run_refs(struct app *a) {
	const char *want;

	for (int i = 0; i < 2 && (want = app_ref_wanted(a)); i++) {
		char path[APP_PATH], file[2 * APP_PATH], *buf = NULL;
		size_t len = 0;

		snprintf(path, sizeof(path), "%s", want);
		app_ref_file(a, path, file, sizeof(file));
		if (files_read(file, FILES_MAX, &buf, &len) != FILES_OK)
			buf = NULL;
		app_ref_loaded(a, path, buf, len);
		free(buf);
	}
}

static void run_pick_done(struct app *a, const SDL_UserEvent *u) {
	char *path = u->data1, *why = u->data2;

	run_picking = 0;
	if (why)
		app_say(a, TEXT_WINDOW_DIALOG, why, NULL);
	if (path && u->code == RUN_PICK_OPEN)
		run_load(a, path, 0);
	else if (path && u->code == RUN_PICK_SAVE)
		run_save_as(a, path);
	else if (path && u->code == RUN_PICK_EXPORT)
		run_export(a, path);
	else if (path && u->code == RUN_PICK_REF)
		run_ref_add(a, path);
	else if (path)
		run_view_theme(a, path);
	SDL_free(path);
	SDL_free(why);
}

static void run_ter_split(size_t len) {
	unsigned char *p = run_ter_data, *end = run_ter_data + len;
	int k = 0;

	while (p < end && k < 2 * RUN_TER_SIZES) {
		unsigned char *nl = memchr(p, '\n', (size_t)(end - p));
		unsigned char *next = nl ? nl + 1 : end;

		if (end - p >= 9 && !SDL_strncasecmp((const char *)p, "startfont", 9)) {
			if (k)
				run_ter[k - 1].len =
				    (size_t)(p - (const unsigned char *)run_ter[k - 1].data);
			run_ter[k++].data = p;
		}
		p = next;
	}
	if (k)
		run_ter[k - 1].len =
		    (size_t)(end - (const unsigned char *)run_ter[k - 1].data);
}

static int run_terminus(void) {
	const unsigned char *gz = embed_terminus;
	size_t n = (size_t)(embed_terminus_end - embed_terminus), len;
	z_stream z;
	int ok;

	if (run_ter_data)
		return 0;
	if (n < 18)
		return -1;
	len = (size_t)gz[n - 4] | (size_t)gz[n - 3] << 8 | (size_t)gz[n - 2] << 16 |
	      (size_t)gz[n - 1] << 24;
	if (!len || !(run_ter_data = malloc(len)))
		return -1;
	memset(&z, 0, sizeof(z));
	if (inflateInit2(&z, 16 + MAX_WBITS) != Z_OK) {
		free(run_ter_data);
		run_ter_data = NULL;
		return -1;
	}
	z.next_in = (Bytef *)gz;
	z.avail_in = (uInt)n;
	z.next_out = run_ter_data;
	z.avail_out = (uInt)len;
	ok = inflate(&z, Z_FINISH) == Z_STREAM_END && z.total_out == len;
	inflateEnd(&z);
	if (!ok) {
		free(run_ter_data);
		run_ter_data = NULL;
		return -1;
	}
	run_ter_split(len);
	return 0;
}

static int run_ter_fit(int px, int *size) {
	for (int s = px; s >= run_ter_px[0]; s--)
		for (int i = RUN_TER_SIZES - 1; i >= 0; i--)
			if (s % run_ter_px[i] == 0 && run_ter[2 * i + 1].len) {
				*size = s;
				return i;
			}
	return -1;
}

static int run_fonts(struct app *a) {
	float k = SDL_GetWindowDisplayScale(run_win);
	int px = (int)lroundf(RUN_FONT_PX * (k > 0 ? k : 1.0f)), t, n = 0;
	struct tdraw_font_face mono[2], bold[2];
	struct tdraw_font_metrics m;
	struct tdraw_font *f, *b;
	const char *err = NULL;

	t = run_terminus() ? -1 : run_ter_fit(px, &px);
	if (t >= 0) {
		mono[n] = run_ter[2 * t];
		bold[n++] = run_ter[2 * t + 1];
	}
	mono[n] = (struct tdraw_font_face){embed_mono,
	                                   (size_t)(embed_mono_end - embed_mono)};
	bold[n++] = (struct tdraw_font_face){embed_bold,
	                                     (size_t)(embed_bold_end - embed_bold)};
	if (!(f = tdraw_font_mem(mono, n, px, &err))) {
		run_say(a, TEXT_WINDOW_FONT, err ? err : "", NULL);
		return -1;
	}
	b = tdraw_font_mem(bold, n, px, &err);
	tdraw_font_metrics(f, &m);
	if (m.cell < 1 || m.height < 1) {
		tdraw_font_free(f);
		tdraw_font_free(b);
		run_say(a, TEXT_WINDOW_FONT, "", NULL);
		return -1;
	}
	comp_fonts(&run_screen.comp, f, b);
	tdraw_font_free(run_font);
	tdraw_font_free(run_bold);
	run_font = f;
	run_bold = b;
	run_cw = m.cell;
	run_ch = m.height * 3 / 2;
	return 0;
}

static void run_resize(struct app *a) {
	int w = 0, h = 0;

	SDL_GetWindowSizeInPixels(run_win, &w, &h);
	app_resize(a, w / run_cw, h / run_ch, run_cw, run_ch);
	screen_stale(&run_screen);
}

static void run_title(struct app *a) {
	const char *shown = app_shown(a) ? app_shown(a) : "";
	char t[APP_PATH + 64];

	if (run_titled[0] && !strcmp(run_titled + 1, shown))
		return;
	if (shown[0]) {
		const char *args[1] = {env_base(shown)};

		text_fill(t, sizeof(t), text_get(&a->text, TEXT_WINDOW_TITLE_FILE),
		          args, 1);
	} else {
		snprintf(t, sizeof(t), "%s", text_get(&a->text, TEXT_WINDOW_TITLE));
	}
	SDL_SetWindowTitle(run_win, t);
	run_titled[0] = 1;
	snprintf(run_titled + 1, sizeof(run_titled) - 1, "%s", shown);
}

static void run_pointer(struct app *a, int kind, float x, float y, int button,
                        int pen) {
	float k = SDL_GetWindowPixelDensity(run_win);
	struct pev ev;

	memset(&ev, 0, sizeof(ev));
	ev.kind = kind;
	ev.x = (int)floorf(x * (k > 0 ? k : 1.0f));
	ev.y = (int)floorf(y * (k > 0 ? k : 1.0f));
	ev.button = button;
	ev.mods = input_mods(SDL_GetModState());
	if (pen) {
		ev.axes = run_pen.axes;
		ev.pressure = (int)lroundf(run_pen.pressure * PRESSURE_MAX);
		ev.tilt_x = (int)lroundf(run_pen.tilt_x);
		ev.tilt_y = (int)lroundf(run_pen.tilt_y);
		ev.eraser = run_pen.eraser;
	}
	app_pointer(a, &ev);
}

static int run_held(SDL_MouseButtonFlags state) {
	return state & SDL_BUTTON_LMASK   ? 0
	       : state & SDL_BUTTON_RMASK ? 1
	       : state & SDL_BUTTON_MMASK ? 2
	                                  : -1;
}

static void run_keys(struct app *a, const char *utf8) {
	uint32_t cp[RUN_TEXT];
	size_t n = input_text(utf8, cp, RUN_TEXT);

	for (size_t i = 0; i < n; i++)
		app_key(a, (struct key){cp[i], 0});
}

static void run_key(struct app *a, const SDL_KeyboardEvent *k) {
	SDL_Keycode shifted =
	    SDL_GetKeyFromScancode(k->scancode, k->mod & SDL_KMOD_SHIFT, false);
	unsigned mods = input_mods(k->mod);
	struct key key;

	if (a->dlg != DLG_NONE && a->nfields &&
	    ((k->key == SDLK_V && mods == KEY_CTRL) ||
	     (k->key == SDLK_INSERT && mods == KEY_SHIFT))) {
		char *text = SDL_GetClipboardText();

		if (text)
			run_keys(a, text);
		SDL_free(text);
		return;
	}
	if (input_key(k->key, shifted, k->mod, &key))
		app_key(a, key);
}

static void run_pen_axis(const SDL_PenAxisEvent *e) {
	switch (e->axis) {
	case SDL_PEN_AXIS_PRESSURE:
		run_pen.pressure = e->value;
		run_pen.axes |= AXIS_PRESSURE;
		break;
	case SDL_PEN_AXIS_XTILT:
		run_pen.tilt_x = e->value;
		run_pen.axes |= AXIS_TILT;
		break;
	case SDL_PEN_AXIS_YTILT:
		run_pen.tilt_y = e->value;
		run_pen.axes |= AXIS_TILT;
		break;
	default:
		break;
	}
}

static void run_pen_state(struct app *a, SDL_PenInputFlags state, float x,
                          float y) {
	int eraser, b = input_pen(state, &eraser);

	run_pen.x = x;
	run_pen.y = y;
	if (b == run_pen.button && eraser == run_pen.eraser) {
		run_pointer(a, PEV_MOVE, x, y, b, 1);
		return;
	}
	if (run_pen.button >= 0)
		run_pointer(a, PEV_UP, x, y, run_pen.button, 1);
	run_pen.button = b;
	run_pen.eraser = eraser;
	run_pointer(a, b >= 0 ? PEV_DOWN : PEV_MOVE, x, y, b, 1);
}

static void run_event(struct app *a, const SDL_Event *e) {
	switch (e->type) {
	case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
		app_act(a, ACT_QUIT, 1);
		break;
	case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
		if (run_fonts(a) == 0)
			run_resize(a);
		break;
	case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
		run_resize(a);
		break;
	case SDL_EVENT_WINDOW_EXPOSED:
		screen_stale(&run_screen);
		break;
	case SDL_EVENT_WINDOW_MOUSE_LEAVE:
		run_pointer(a, PEV_LEAVE, 0, 0, -1, 0);
		break;
	case SDL_EVENT_KEY_DOWN:
		run_key(a, &e->key);
		break;
	case SDL_EVENT_TEXT_INPUT:
		run_keys(a, e->text.text);
		break;
	case SDL_EVENT_MOUSE_MOTION:
		if (e->motion.which != SDL_PEN_MOUSEID)
			run_pointer(a, PEV_MOVE, e->motion.x, e->motion.y,
			            run_held(e->motion.state), 0);
		break;
	case SDL_EVENT_MOUSE_BUTTON_DOWN:
	case SDL_EVENT_MOUSE_BUTTON_UP:
		if (e->button.which != SDL_PEN_MOUSEID &&
		    input_button(e->button.button) >= 0)
			run_pointer(a, e->button.down ? PEV_DOWN : PEV_UP, e->button.x,
			            e->button.y, input_button(e->button.button), 0);
		break;
	case SDL_EVENT_MOUSE_WHEEL:
		if (e->wheel.which != SDL_PEN_MOUSEID && e->wheel.integer_y) {
			struct pev ev;
			float k = SDL_GetWindowPixelDensity(run_win);

			memset(&ev, 0, sizeof(ev));
			ev.kind = PEV_WHEEL;
			ev.x = (int)floorf(e->wheel.mouse_x * (k > 0 ? k : 1.0f));
			ev.y = (int)floorf(e->wheel.mouse_y * (k > 0 ? k : 1.0f));
			ev.button = -1;
			ev.mods = input_mods(SDL_GetModState());
			ev.wheel = e->wheel.direction == SDL_MOUSEWHEEL_FLIPPED
			               ? -e->wheel.integer_y
			               : e->wheel.integer_y;
			app_pointer(a, &ev);
		}
		break;
	case SDL_EVENT_PEN_AXIS:
		run_pen_axis(&e->paxis);
		break;
	case SDL_EVENT_PEN_DOWN:
	case SDL_EVENT_PEN_UP:
		run_pen_state(a, e->ptouch.pen_state, e->ptouch.x, e->ptouch.y);
		break;
	case SDL_EVENT_PEN_BUTTON_DOWN:
	case SDL_EVENT_PEN_BUTTON_UP:
		run_pen_state(a, e->pbutton.pen_state, e->pbutton.x, e->pbutton.y);
		break;
	case SDL_EVENT_PEN_MOTION:
		run_pen_state(a, e->pmotion.pen_state, e->pmotion.x, e->pmotion.y);
		break;
	case SDL_EVENT_PEN_PROXIMITY_OUT:
		run_pen_state(a, 0, run_pen.x, run_pen.y);
		break;
	default:
		if (e->type == run_pick_event)
			run_pick_done(a, &e->user);
		break;
	}
}

static int run_requests(struct app *a) {
	for (;;) {
		switch (app_take_req(a)) {
		case REQ_NONE:
			return 0;
		case REQ_OPEN:
			run_pick(a, RUN_PICK_OPEN);
			break;
		case REQ_SAVE:
			run_save(a, NULL);
			break;
		case REQ_SAVE_AS:
			run_pick(a, RUN_PICK_SAVE);
			break;
		case REQ_EXPORT:
			run_pick(a, RUN_PICK_EXPORT);
			break;
		case REQ_REF_ADD:
			run_pick(a, RUN_PICK_REF);
			break;
		case REQ_THEME:
			run_pick(a, RUN_PICK_THEME);
			break;
		case REQ_SETTINGS:
			run_save_settings(a);
			break;
		case REQ_QUIT:
			return 1;
		default:
			break;
		}
	}
}

static void run_look(int look) {
	static const SDL_SystemCursor sys[] = {SDL_SYSTEM_CURSOR_DEFAULT,
	                                       SDL_SYSTEM_CURSOR_CROSSHAIR,
	                                       SDL_SYSTEM_CURSOR_MOVE};

	if (look == run_look_now || look < 0 || look > LOOK_MOVE)
		return;
	if (!run_cursor[look])
		run_cursor[look] = SDL_CreateSystemCursor(sys[look]);
	if (run_cursor[look] && SDL_SetCursor(run_cursor[look]))
		run_look_now = look;
}

static int run_draw(struct app *a) {
	run_title(a);
	run_refs(a);
	if (doc_flush(a->doc) < 0 || scene_build(&run_scene, a) < 0 ||
	    screen_frame(&run_screen, &run_scene, a) < 0) {
		app_say(a, TEXT_ERR_MEMORY, NULL, NULL);
		return -1;
	}
	run_look(run_scene.look);
	return 0;
}

static int run_step(struct app *a, Sint32 wait) {
	SDL_Event e;

	if (run_draw(a) < 0 && run_draw(a) < 0)
		return -1;
	if (SDL_WaitEventTimeout(&e, wait))
		do {
			if (e.type == SDL_EVENT_QUIT)
				return -1;
			run_event(a, &e);
		} while (SDL_PollEvent(&e));
	app_tick(a, SDL_GetTicks());
	return run_requests(a);
}

static int run_loop(struct app *a) {
	for (;;) {
		Uint64 now = SDL_GetTicks(), next = app_tick(a, now);
		Sint32 wait =
		    next > now
		        ? (Sint32)(next - now < 0x7fffffff ? next - now : 0x7fffffff)
		    : next ? 0
		           : -1;
		int rc = run_step(a, wait);

		if (rc)
			return rc < 0 ? 1 : 0;
	}
}

static int run_window(struct app *a) {
	SDL_SetHint(SDL_HINT_QUIT_ON_LAST_WINDOW_CLOSE, "0");
	SDL_SetAppMetadata(text_get(&a->text, TEXT_WINDOW_TITLE), TESSEL_VERSION,
	                   "tessel");
	if (!SDL_Init(SDL_INIT_VIDEO)) {
		run_say(a, TEXT_WINDOW_START, SDL_GetError(), NULL);
		return -1;
	}
	if (!(run_pick_event = SDL_RegisterEvents(1)) ||
	    !SDL_CreateWindowAndRenderer(
	        text_get(&a->text, TEXT_WINDOW_TITLE), RUN_W, RUN_H,
	        SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY, &run_win,
	        &run_ren)) {
		run_say(a, TEXT_WINDOW_START, SDL_GetError(), NULL);
		return -1;
	}
	SDL_SetWindowMinimumSize(run_win, RUN_MIN_W, RUN_MIN_H);
	SDL_SetRenderVSync(run_ren, 1);
	screen_init(&run_screen, run_ren);
	if (run_fonts(a) < 0)
		return -1;
	SDL_StartTextInput(run_win);
	run_resize(a);
	return 0;
}

static void run_close(void) {
	for (int i = 0; i <= LOOK_MOVE; i++) {
		if (run_cursor[i])
			SDL_DestroyCursor(run_cursor[i]);
		run_cursor[i] = NULL;
	}
	run_look_now = LOOK_ARROW;
	screen_free(&run_screen);
	tdraw_font_free(run_font);
	tdraw_font_free(run_bold);
	run_font = run_bold = NULL;
	free(run_ter_data);
	run_ter_data = NULL;
	memset(run_ter, 0, sizeof(run_ter));
	if (run_ren)
		SDL_DestroyRenderer(run_ren);
	if (run_win)
		SDL_DestroyWindow(run_win);
	run_ren = NULL;
	run_win = NULL;
	SDL_Quit();
}

static void run_end(void) {
	run_close();
	scene_free(&run_scene);
	app_free(&run_app);
	free(run_base);
	run_base = NULL;
}

static int run_icons(void) {
	char dir[APP_PATH], path[APP_PATH + 64];

	if (icons_init(&run_icon_set) < 0)
		return -1;
	run_scene.icons = &run_icon_set;
	if (env_settings_dir(dir, sizeof(dir)) < 0)
		return 0;
	for (int i = 0; i < ICON_COUNT; i++)
		for (int k = 0; k < 2; k++) {
			char *buf = NULL;
			size_t len = 0;

			snprintf(path, sizeof(path), "%s%cicons%c%s.%s", dir, ENV_SEP,
			         ENV_SEP, icon_name(i), k ? "toas" : "toa");
			if (files_read(path, RUN_ICON_MAX, &buf, &len) != FILES_OK)
				continue;
			icons_set(&run_icon_set, i, buf, len);
			free(buf);
			break;
		}
	return 0;
}

static int run_start(const char *file) {
	struct app *a = &run_app;
	size_t len;
	char *settings = run_settings(&len);

	if (app_init(a, settings, len) < 0) {
		free(settings);
		return -1;
	}
	free(settings);
	app_dialogs(a, 1);
	run_base = run_theme(a);
	app_theme(a, run_base);
	scene_init(&run_scene);
	if (run_icons() < 0 || run_window(a) < 0)
		goto fail;
	if (file) {
		if (run_load(a, file, 1) < 0)
			goto fail;
	} else if (app_new_doc(a, RUN_NEW, RUN_NEW) < 0) {
		run_say(a, TEXT_RUN_OPEN, "", SDL_GetError());
		goto fail;
	} else if (app_dialog(a, DLG_NEW, 0) < 0) {
		goto fail;
	}
	return 0;
fail:
	run_end();
	return -1;
}

int out_run(const char *file) {
	int rc;

	if (run_start(file) < 0)
		return 1;
	rc = run_loop(&run_app);
	run_end();
	return rc;
}
