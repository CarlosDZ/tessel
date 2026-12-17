#include <stdlib.h>
#include <string.h>

#include "anim.c"
#include "doc.c"
#include "keys.c"
#include "layout.c"
#include "settings.c"
#include "test.h"
#include "text-langs.c"
#include "text.c"
#include "tile.c"
#include "undo.c"

static struct settings a, b;
static char buf[16384];
static struct text en, es;

static int same_keys(const struct keymap *x, const struct keymap *y) {
	static struct binding bx[KEYS_MAX], by[KEYS_MAX];

	for (int act = 0; act < ACT_COUNT; act++) {
		int nx = keys_of(x, act, bx, KEYS_MAX),
		    ny = keys_of(y, act, by, KEYS_MAX);

		if (nx != ny)
			return 0;
		for (int i = 0; i < nx; i++)
			if (bx[i].n != by[i].n ||
			    memcmp(bx[i].k, by[i].k, (size_t)bx[i].n * sizeof(bx[i].k[0])))
				return 0;
	}
	return 1;
}

static int same(const struct settings *x, const struct settings *y) {
	return x->lang == y->lang && x->pressure_size == y->pressure_size &&
	       x->pressure_density == y->pressure_density && x->tilt == y->tilt &&
	       x->buttons == y->buttons && x->grid == y->grid &&
	       x->under == y->under && x->under_argb == y->under_argb &&
	       x->nws == y->nws && x->ws == y->ws &&
	       !memcmp(x->w, y->w, sizeof(x->w)) &&
	       x->tmpl_scale == y->tmpl_scale && x->ntmpl == y->ntmpl &&
	       !memcmp(x->tmpl, y->tmpl, sizeof(x->tmpl)) &&
	       same_keys(&x->keys, &y->keys);
}

static int round_trip(void) {
	size_t n = settings_write(&a, buf, sizeof(buf));

	settings_init(&b);
	return n < sizeof(buf) && settings_read(&b, buf, n) == 0 && same(&a, &b);
}

static int bad(const char *text, int err, int line) {
	settings_init(&b);
	return settings_read(&b, text, strlen(text)) == -2 && b.err == err &&
	       b.err_line == line;
}

static void test_defaults(void) {
	settings_init(&a);
	settings_workspaces(&a, &en);
	CHECK(a.nws == 2 && !strcmp(a.w[0].name, "Draw") &&
	          !strcmp(a.w[1].name, "Animate") && a.pressure_size && a.tilt &&
	          a.lang == 0 && a.grid && a.under == UNDER_CHECKER &&
	          a.tmpl_scale == 3 && !a.ntmpl,
	      "English, the pen on, the grid, a checker and two workspaces to "
	      "start with, and no templates at 3x");
	CHECK(round_trip() && !strstr(buf, "keys {"),
	      "the defaults come back, without keys");
	settings_workspaces(&a, &es);
	CHECK(!strcmp(a.w[0].name, "Dibujar"), "named in the language in use");
	settings_init(&b);
	CHECK(settings_read(&b, "language = es\n", 14) == 0 && b.lang == 1 &&
	          b.nws == 0,
	      "a file without workspaces leaves them to the defaults");
}

static void test_changed(void) {
	struct binding k[4];
	struct drop d = {DROP_FLOAT, 0, 0, 0, 30, 8};
	int clash;

	settings_init(&a);
	settings_workspaces(&a, &en);
	a.lang = text_lang("es");
	a.tilt = 0;
	a.buttons = BUTTONS_BOTH;
	a.grid = 0;
	a.under = UNDER_COLOR;
	a.under_argb = 0xff0a0b0cu;
	CHECK(settings_ws_add(&a, 1, "Mi \"espacio\" \\ \xc3\xb1") == 2 &&
	          layout_move(&a.w[2].lay, PANEL_LAYERS, &d) == 0,
	      "a third workspace, with a floating panel");
	a.ws = 2;
	keys_set(&a.keys, ACT_UNDO, k, keys_parse("ctrl+u, q", ACT_UNDO, k, 4),
	         &clash);
	keys_set(&a.keys, ACT_REDO, k, 0, &clash);
	keys_set(&a.keys, ACT_GRID, k, keys_parse("f5", ACT_GRID, k, 4), &clash);
	a.tmpl_scale = 5;
	CHECK(settings_tmpl_add(&a, "Icono \"x\"", 24, 24) == 0 &&
	          settings_tmpl_add(&a, "Sky", 320, 180) == 1 &&
	          settings_tmpl_add(&a, "", 8, 8) == -2 &&
	          settings_tmpl_add(&a, "Big", 4096, 8) == -2,
	      "a template has a name and a size a drawing can have");
	CHECK(round_trip() && strstr(buf, "template_scale = 5\n") &&
	          strstr(buf, "template {\n\tname = \"Sky\"\n\tsize = 320 180\n}"),
	      "templates come back, with the scale");
	CHECK(settings_tmpl_set(&a, 1, "Sea", 32, 16) == 0 &&
	          settings_tmpl_set(&a, 2, "Sea", 32, 16) == -2 &&
	          settings_tmpl_del(&a, 0) == 0 && a.ntmpl == 1 &&
	          !strcmp(a.tmpl[0].name, "Sea") && a.tmpl[0].w == 32 &&
	          settings_tmpl_del(&a, 1) == -2,
	      "a template is changed and deleted in its place");
	CHECK(round_trip() && strstr(buf, "keys {") &&
	          strstr(buf, "\tredo = \"\"\n") &&
	          strstr(buf, "\tgrid = \"f5\"\n") && strstr(buf, "grid = no\n") &&
	          strstr(buf, "background = 0a0b0c\n"),
	      "changed settings come back, keeping only the changed keys");
	CHECK(settings_ws_name(&a, 0, "") == -2 &&
	          settings_ws_add(&a, 7, "x") == -2,
	      "a workspace has a name and comes from another");
	CHECK(settings_ws_del(&a, 0) == 0 && a.nws == 2 && a.ws == 1 &&
	          !strcmp(a.w[0].name, "Animate"),
	      "deleting a workspace keeps the one in use");
	settings_ws_del(&a, 1);
	CHECK(a.ws == 0 && settings_ws_del(&a, 0) == -2,
	      "the last workspace stays");
}

static void test_errors(void) {
	CHECK(bad("language = es\nzoom = 3\n", SETTINGS_KEY, 2) &&
	          bad("tilt = maybe\n", SETTINGS_VALUE, 1) &&
	          bad("language = xx\n", SETTINGS_VALUE, 1) &&
	          bad("buttons = big\n", SETTINGS_VALUE, 1) &&
	          bad("background = 0a0b0\n", SETTINGS_VALUE, 1) &&
	          bad("background = white\n", SETTINGS_VALUE, 1) &&
	          bad("current_workspace = 99\n", SETTINGS_VALUE, 1) &&
	          bad("template_scale = 9\n", SETTINGS_VALUE, 1) &&
	          bad("template {\n\tname = \"A\"\n}\n", SETTINGS_VALUE, 1) &&
	          bad("template {\n\tname = \"A\"\n\tsize = 0 4\n}\n",
	              SETTINGS_VALUE, 3) &&
	          bad("template {\n\tsize = 4\n}\n", SETTINGS_VALUE, 2) &&
	          bad("template {\n\tcolor = 3\n}\n", SETTINGS_KEY, 2) &&
	          bad("theme {\n}\n", SETTINGS_KEY, 1) &&
	          bad("keys {\n\tjump = \"j\"\n}\n", SETTINGS_KEY, 2) &&
	          bad("keys {\n\tundo = \"ctrl+\"\n}\n", SETTINGS_VALUE, 2) &&
	          bad("workspace {\n\tname = \"A\"\n\twidth = 3\n}\n", SETTINGS_KEY,
	              3) &&
	          bad("workspace {\n\tname = A\n}\n", SETTINGS_VALUE, 2) &&
	          bad("workspace {\n\tleft = 3\n}\n", SETTINGS_VALUE, 1) &&
	          bad("workspace {\n\tname = \"A\"\n\tgroup = \"left 3 0 tools "
	              "tools\"\n}\n",
	              SETTINGS_VALUE, 1),
	      "a bad setting says what and where");
	CHECK(bad("keys {\n\tundo = \"h\"\n}\n", SETTINGS_CLASH, 2) &&
	          b.err_act == ACT_LEFT,
	      "keys that clash name the other action");
	CHECK(bad("tilt = \"no\n", SETTINGS_SYNTAX, 1) && b.err_text[0],
	      "a broken line gives the message of libconf");
}

int main(void) {
	text_load(&en, 0);
	text_load(&es, text_lang("es"));
	test_defaults();
	test_changed();
	test_errors();
	text_free(&en);
	text_free(&es);
	return test_summary();
}
