#include <SDL3/SDL.h>
#include <stdlib.h>
#include <string.h>

#include "anim.c"
#include "app.c"
#include "ase.c"
#include "decode.c"
#include "doc.c"
#include "export.c"
#include "gif.c"
#include "icon-art.c"
#include "icons.c"
#include "import.c"
#include "keys.c"
#include "layout.c"
#include "paint.c"
#include "png.c"
#include "project.c"
#include "refs.c"
#include "scene.c"
#include "select.c"
#include "settings.c"
#include "templates.c"
#include "text-langs.c"
#include "text.c"
#include "theme.c"
#include "tile.c"
#include "tool.c"
#include "ui.c"
#include "undo.c"
#include "view.c"

#include "compose.c"
#include "env.c"
#include "files.c"
#include "input.c"
#include "screen.c"

#include "run.c"

#include "test.h"

#define REF_DIR "tests/ref"

static char dir[1024], file[1100], bare[1100], theme_file[1100], shot[1100],
    ref[1100];
static int writing;

static void pick(int kind, SDL_DialogFileCallback cb, void *k) {
	const char *list[2] = {NULL, NULL};

	list[0] = kind == RUN_PICK_SAVE     ? bare
	          : kind == RUN_PICK_OPEN   ? file
	          : kind == RUN_PICK_EXPORT ? shot
	          : kind == RUN_PICK_REF    ? ref
	                                    : theme_file;
	cb(k, list, 0);
}

static const struct run_hooks hooks = {pick};

static int settle(void) {
	for (int i = 0; i < 2; i++)
		if (run_step(&run_app, 0))
			return -1;
	return 0;
}

static void push_key(SDL_Keycode key, SDL_Scancode sc, SDL_Keymod mod) {
	SDL_Event e;

	SDL_zero(e);
	e.type = SDL_EVENT_KEY_DOWN;
	e.key.windowID = SDL_GetWindowID(run_win);
	e.key.key = key;
	e.key.scancode = sc;
	e.key.mod = mod;
	e.key.down = true;
	SDL_PushEvent(&e);
}

static void push_button(int down, float x, float y) {
	SDL_Event e;

	SDL_zero(e);
	e.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
	e.button.windowID = SDL_GetWindowID(run_win);
	e.button.button = SDL_BUTTON_LEFT;
	e.button.down = down;
	e.button.clicks = 1;
	e.button.x = x;
	e.button.y = y;
	SDL_PushEvent(&e);
}

static void push_motion(float x, float y) {
	SDL_Event e;

	SDL_zero(e);
	e.type = SDL_EVENT_MOUSE_MOTION;
	e.motion.windowID = SDL_GetWindowID(run_win);
	e.motion.state = SDL_BUTTON_LMASK;
	e.motion.x = x;
	e.motion.y = y;
	SDL_PushEvent(&e);
}

static SDL_Surface *capture(void) {
	SDL_Surface *s = NULL, *c;
	SDL_Texture *t;
	int w, h;

	if (!SDL_GetCurrentRenderOutputSize(run_ren, &w, &h) ||
	    !(t = SDL_CreateTexture(run_ren, SDL_PIXELFORMAT_ARGB8888,
	                            SDL_TEXTUREACCESS_TARGET, w, h)))
		return NULL;
	if (SDL_SetRenderTarget(run_ren, t) && screen_draw(&run_screen) == 0)
		s = SDL_RenderReadPixels(run_ren, NULL);
	SDL_SetRenderTarget(run_ren, NULL);
	SDL_DestroyTexture(t);
	if (!s)
		return NULL;
	c = SDL_ConvertSurface(s, SDL_PIXELFORMAT_ARGB8888);
	SDL_DestroySurface(s);
	return c;
}

static long differ(SDL_Surface *a, SDL_Surface *b) {
	long n = 0;

	if (a->w != b->w || a->h != b->h)
		return -1;
	for (int y = 0; y < a->h; y++) {
		const uint32_t *p =
		    (const uint32_t *)((const uint8_t *)a->pixels + y * a->pitch);
		const uint32_t *q =
		    (const uint32_t *)((const uint8_t *)b->pixels + y * b->pitch);

		for (int x = 0; x < a->w; x++)
			n += (p[x] & 0xffffff) != (q[x] & 0xffffff);
	}
	return n;
}

static int same_as(const char *name) {
	char ref[1200], out[1200];
	SDL_Surface *got = capture(), *want = NULL, *conv = NULL;
	long n = -1;

	if (!got)
		return 0;
	snprintf(ref, sizeof(ref), "%s/%s.png", REF_DIR, name);
	if (writing) {
		int ok = SDL_SavePNG(got, ref);

		SDL_DestroySurface(got);
		return ok;
	}
	if ((want = SDL_LoadPNG(ref)) &&
	    (conv = SDL_ConvertSurface(want, SDL_PIXELFORMAT_ARGB8888)))
		n = differ(got, conv);
	if (n) {
		snprintf(out, sizeof(out), "%s/%s.png", dir, name);
		SDL_SavePNG(got, out);
		printf("# %s: %ld pixels differ, see %s\n", name, n, out);
	}
	SDL_DestroySurface(want);
	SDL_DestroySurface(conv);
	SDL_DestroySurface(got);
	return n == 0;
}

static void canvas_at(float *x, float *y) {
	const struct app *a = &run_app;

	*x = (float)(a->place.canvas.x * a->cw + a->place.canvas.w * a->cw / 2);
	*y = (float)(a->place.canvas.y * a->ch + a->place.canvas.h * a->ch / 2);
}

static void test_start(void) {
	CHECK(run_start(NULL) == 0, "the window opens without a file");
	CHECK(settle() == 0, "and settles");
	CHECK(run_app.dlg == DLG_NEW, "without a file it asks for a new drawing");
	CHECK(!strcmp(SDL_GetWindowTitle(run_win), "Tessel"),
	      "the title has no file yet");
	CHECK(same_as("window-new"), "the dialog looks as it did");
	push_key(SDLK_RETURN, SDL_SCANCODE_RETURN, 0);
	CHECK(settle() == 0 && run_app.dlg == DLG_NONE,
	      "enter takes the new drawing");
	CHECK(same_as("window-canvas"), "the empty canvas looks as it did");
}

static void test_idle(void) {
	unsigned long frames = run_screen.frames;

	for (int i = 0; i < 4; i++)
		run_step(&run_app, 0);
	CHECK(run_screen.frames == frames, "with no change, no frame");
}

static int swatch_at(int index, float *x, float *y) {
	const struct app *a = &run_app;

	for (int i = 0; i < a->nit; i++) {
		const struct item *it = &a->it[i];

		if (it->kind == IT_SWATCH && it->b < 0 && it->a == index) {
			*x = (float)(it->r.x * a->cw + a->cw / 2);
			*y = (float)(it->r.y * a->ch + a->ch / 2);
			return 1;
		}
	}
	return 0;
}

static void test_stroke(void) {
	unsigned long frames = run_screen.frames;
	float x = 0, y = 0;

	CHECK(swatch_at(2, &x, &y), "the palette has a third color");
	push_button(1, x, y);
	push_button(0, x, y);
	CHECK(settle() == 0 && run_app.ed.color[0] == 2,
	      "a click on a color takes it");
	canvas_at(&x, &y);
	push_button(1, x, y);
	for (int i = 1; i <= 8; i++)
		push_motion(x + (float)(i * 12), y + (float)(i * 6));
	push_button(0, x + 96, y + 48);
	CHECK(settle() == 0 && run_screen.frames > frames,
	      "a stroke makes a frame");
	CHECK(app_modified(&run_app), "and changes the drawing");
	CHECK(same_as("window-stroke"), "the stroke looks as it did");
}

static void test_save_open(void) {
	SDL_PathInfo info;
	struct doc *d;
	char *buf, err[DOC_ERR];
	size_t len;

	push_key(SDLK_S, SDL_SCANCODE_S, SDL_KMOD_LCTRL);
	CHECK(settle() == 0 && settle() == 0, "ctrl and s with no name");
	CHECK(SDL_GetPathInfo(file, &info) && info.type == SDL_PATHTYPE_FILE,
	      "asks for one, and a name without extension takes .toap");
	CHECK(!strcmp(run_app.path, file) && !app_modified(&run_app),
	      "the drawing keeps the name and is saved");
	CHECK(!strcmp(SDL_GetWindowTitle(run_win), "drawing.toap - Tessel"),
	      "the title shows the file");
	CHECK(files_read(file, FILES_MAX, &buf, &len) == FILES_OK &&
	          project_load(buf, len, &d, err) == 0,
	      "the file is a project");
	free(buf);
	doc_free(d);
	push_key(SDLK_O, SDL_SCANCODE_O, SDL_KMOD_LCTRL);
	CHECK(settle() == 0 && settle() == 0 && !strcmp(run_app.path, file) &&
	          !app_modified(&run_app),
	      "ctrl and o open the file chosen");
	CHECK(same_as("window-opened"), "opened again, it looks as it did");
}

static void test_export(void) {
	char named[1200], *buf;
	size_t len;

	push_key(SDLK_E, SDL_SCANCODE_E, SDL_KMOD_LCTRL);
	CHECK(settle() == 0 && run_app.dlg == DLG_EXPORT,
	      "ctrl and e ask how to export");
	push_key(SDLK_RETURN, SDL_SCANCODE_RETURN, 0);
	snprintf(named, sizeof(named), "%s.png", shot);
	CHECK(settle() == 0 && settle() == 0 && run_app.dlg == DLG_NONE &&
	          run_app.msg == TEXT_STATUS_EXPORTED,
	      "then ask where, and say it is done");
	CHECK(files_read(named, FILES_MAX, &buf, &len) == FILES_OK && len > 8 &&
	          !memcmp(buf, "\x89PNG", 4),
	      "a name without extension takes the one of the format");
	free(buf);
	run_app.msg = 0;
}

static void test_import(void) {
	static const uint32_t pal[2] = {0, 0xff3366ffu};
	static const uint8_t idx[4] = {1, 0, 0, 1};
	char png[1200];
	struct png p;
	void *out;
	size_t len;

	snprintf(png, sizeof(png), "%s%ctwo.png", dir, ENV_SEP);
	if (png_begin(&p, 2, 2, pal, 2, 0, 0) < 0 || png_frame(&p, idx, NULL, 0) ||
	    png_end(&p, &out, &len) < 0 || files_write(png, out, len) < 0)
		abort();
	png_free(&p);
	free(out);
	CHECK(run_load(&run_app, png, 0) == 0 && run_app.dlg == DLG_IMPORT,
	      "opening a png asks for the cells");
	push_key(SDLK_RETURN, SDL_SCANCODE_RETURN, 0);
	CHECK(settle() == 0 && run_app.doc->w == 2 && app_modified(&run_app) &&
	          !strcmp(SDL_GetWindowTitle(run_win), "two.png - Tessel"),
	      "and the title shows the image until it is saved");
	push_key(SDLK_O, SDL_SCANCODE_O, SDL_KMOD_LCTRL);
	settle();
	run_app.forced = 1;
	app_cmd(&run_app, CMD_DISCARD);
	run_app.forced = 0;
	CHECK(settle() == 0 && settle() == 0 && !strcmp(run_app.path, file) &&
	          !app_modified(&run_app),
	      "the drawing opens again for the tests after this one");
}

static void test_refs(void) {
	static const uint32_t px[4] = {0xffff0000u, 0xff00ff00u, 0xff0000ffu,
	                               0x80ffffffu};
	struct png p;
	void *out;
	size_t len;
	const struct layout *l;

	if (png_begin(&p, 2, 2, NULL, 0, 0, 0) < 0 || png_frame(&p, NULL, px, 0) ||
	    png_end(&p, &out, &len) < 0 || files_write(ref, out, len) < 0)
		abort();
	png_free(&p);
	free(out);
	app_act(&run_app, ACT_REF_ADD, 1);
	CHECK(settle() == 0 && settle() == 0 && run_app.doc->nrefs == 1 &&
	          !strcmp(run_app.doc->refs[0], ref),
	      "a reference is picked from a file");
	ui_build(&run_app);
	l = &run_app.set.w[run_app.set.ws].lay;
	for (int i = 0; i < run_app.nit; i++) {
		const struct item *it = &run_app.it[i];

		if (it->kind == IT_TAB && l->g[it->a].tabs[it->b] == PANEL_REFS) {
			float x = (float)(it->r.x * run_app.cw + run_app.cw / 2),
			      y = (float)(it->r.y * run_app.ch + run_app.ch / 2);

			push_button(1, x, y);
			push_button(0, x, y);
			break;
		}
	}
	app_act(&run_app, ACT_TRACE, 1);
	CHECK(settle() == 0 && run_screen.img[SCENE_REF].t &&
	          run_screen.img[SCENE_REF].w == 2 &&
	          run_screen.img[SCENE_TRACE].t &&
	          run_screen.img[SCENE_TRACE].w == run_app.doc->w,
	      "it is shown in its panel and traced under the canvas");
	CHECK(same_as("window-refs"), "and looks as it did");
	app_act(&run_app, ACT_REF_DEL, 1);
	doc_ref_add(run_app.doc, env_base(ref));
	CHECK(settle() == 0 && app_ref_shown(&run_app) &&
	          !app_ref_shown(&run_app)->bad,
	      "a path saved without its folder is read next to the drawing");
}

static void test_resize(void) {
	int cols = run_app.cols;

	SDL_SetWindowSize(run_win, 900, 560);
	CHECK(settle() == 0 && run_app.cols < cols &&
	          run_app.cols == 900 / run_app.cw,
	      "a smaller window has fewer cells");
	CHECK(same_as("window-small"), "and looks as it did");
}

static void push_pen(Uint32 type, SDL_PenInputFlags state, float x, float y) {
	SDL_Event e;

	SDL_zero(e);
	e.type = type;
	e.pmotion.windowID = SDL_GetWindowID(run_win);
	e.pmotion.which = 1;
	e.pmotion.pen_state = state | SDL_PEN_INPUT_IN_PROXIMITY;
	e.pmotion.x = x;
	e.pmotion.y = y;
	if (type == SDL_EVENT_PEN_DOWN || type == SDL_EVENT_PEN_UP) {
		e.ptouch.eraser = (state & SDL_PEN_INPUT_ERASER_TIP) != 0;
		e.ptouch.down = type == SDL_EVENT_PEN_DOWN;
	} else if (type == SDL_EVENT_PEN_BUTTON_DOWN ||
	           type == SDL_EVENT_PEN_BUTTON_UP) {
		e.pbutton.button = 1;
		e.pbutton.down = type == SDL_EVENT_PEN_BUTTON_DOWN;
	}
	SDL_PushEvent(&e);
}

static int pixel_at(float x, float y) {
	struct app *a = &run_app;
	int dx, dy;

	if (!app_doc_at(a, (int)x, (int)y, &dx, &dy))
		return -1;
	return doc_pixel(a->doc, a->ed.frame, dx, dy);
}

static void test_pen(void) {
	const SDL_PenInputFlags rubber = SDL_PEN_INPUT_ERASER_TIP;
	enum tool tool = run_app.ed.tool;
	float x = 0, y = 0;

	canvas_at(&x, &y);
	CHECK(pixel_at(x, y) > 0, "the stroke is under the pen");
	push_pen(SDL_EVENT_PEN_MOTION, rubber, x - 30, y);
	push_pen(SDL_EVENT_PEN_DOWN, rubber | SDL_PEN_INPUT_DOWN, x - 30, y);
	push_pen(SDL_EVENT_PEN_MOTION, rubber | SDL_PEN_INPUT_DOWN, x + 30, y);
	push_pen(SDL_EVENT_PEN_UP, rubber, x + 30, y);
	CHECK(settle() == 0 && pixel_at(x, y) == 0 && run_app.ed.tool == tool,
	      "the eraser end of the pen erases, and the tool stays");
	push_pen(SDL_EVENT_PEN_MOTION, 0, x, y + 40);
	push_pen(SDL_EVENT_PEN_BUTTON_DOWN, SDL_PEN_INPUT_BUTTON_1, x, y + 40);
	push_pen(SDL_EVENT_PEN_BUTTON_UP, 0, x, y + 40);
	CHECK(settle() == 0 && pixel_at(x, y + 40) == run_app.ed.color[1],
	      "the first button of the pen paints the second color");
	push_pen(SDL_EVENT_PEN_DOWN, SDL_PEN_INPUT_DOWN, x, y - 40);
	push_pen(SDL_EVENT_PEN_UP, 0, x, y - 40);
	CHECK(settle() == 0 && pixel_at(x, y - 40) == run_app.ed.color[0],
	      "its tip paints the first");
}

static void test_settings(void) {
	char path[1200];
	SDL_PathInfo info;

	snprintf(path, sizeof(path), "%s%c%s%csettings", dir, ENV_SEP,
#ifdef _WIN32
	         "Tessel",
#else
	         "tessel",
#endif
	         ENV_SEP);
	run_save_settings(&run_app);
	CHECK(SDL_GetPathInfo(path, &info) && info.type == SDL_PATHTYPE_FILE,
	      "settings go in the folder of the user");
}

int main(int argc, char **argv) {
	const char *w = SDL_getenv("TESSEL_REF");

	(void)argc;
	writing = w && !strcmp(w, "write");
	if (argv[0][0] == '/' || argv[0][0] == '\\' ||
	    (argv[0][0] && argv[0][1] == ':')) {
		snprintf(dir, sizeof(dir), "%s.d", argv[0]);
	} else {
		char *here = SDL_GetCurrentDirectory();

		if (!here)
			return 1;
		snprintf(dir, sizeof(dir), "%s%s.d", here,
		         argv[0][0] == '.' && (argv[0][1] == '/' || argv[0][1] == '\\')
		             ? argv[0] + 2
		             : argv[0]);
		SDL_free(here);
	}
	snprintf(file, sizeof(file), "%s%cdrawing.toap", dir, ENV_SEP);
	snprintf(bare, sizeof(bare), "%s%cdrawing", dir, ENV_SEP);
	snprintf(theme_file, sizeof(theme_file), "%s%ctheme", dir, ENV_SEP);
	snprintf(shot, sizeof(shot), "%s%cshot", dir, ENV_SEP);
	snprintf(ref, sizeof(ref), "%s%cref.png", dir, ENV_SEP);
	SDL_RemovePath(file);
	SDL_CreateDirectory(dir);
#ifdef _WIN32
	SDL_setenv_unsafe("APPDATA", dir, 1);
#else
	SDL_setenv_unsafe("XDG_CONFIG_HOME", dir, 1);
	SDL_setenv_unsafe("HOME", dir, 1);
#endif
	SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "offscreen");
	SDL_SetHint(SDL_HINT_RENDER_DRIVER, "software");
	SDL_SetHint(SDL_HINT_FRAMEBUFFER_ACCELERATION, "0");
	run_hooks = &hooks;
	test_start();
	test_idle();
	test_stroke();
	test_idle();
	test_save_open();
	test_export();
	test_import();
	test_resize();
	test_idle();
	test_pen();
	test_settings();
	test_refs();
	run_end();
	return test_summary();
}
