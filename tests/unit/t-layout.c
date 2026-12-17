#include <stdlib.h>
#include <string.h>

#include "layout.c"
#include "test.h"
#include "text-langs.c"
#include "text.c"

static struct tconf g;

static int is(struct rect r, int x, int y, int w, int h) {
	return r.x == x && r.y == y && r.w == w && r.h == h;
}

static int at(const struct place *p, const struct layout *l, int panel, int x,
              int y, int w, int h) {
	return is(p->group[layout_panel(l, panel, NULL)], x, y, w, h);
}

static int reread(const struct layout *l, struct layout *out) {
	static char text[4096];
	size_t n = layout_write(l, text, sizeof(text));

	memset(out, 0, sizeof(*out));
	if (n >= sizeof(text) || tconf_parse(text, n, &g))
		return -1;
	for (int i = 0; i < g.n; i++)
		if (layout_read(out, g.items[i].key, g.items[i].value) < 0)
			return -1;
	return layout_ok(out);
}

static int read_one(struct layout *l, const char *key, const char *value) {
	memset(l, 0, sizeof(*l));
	return layout_read(l, key, value);
}

static void test_place(void) {
	struct layout l;
	struct place p;

	layout_draw(&l);
	layout_place(&l, 160, 45, &p);
	CHECK(is(p.menu, 0, 0, 160, 1) && is(p.bar, 0, 1, 160, 1) &&
	          is(p.status, 0, 44, 160, 1) && is(p.canvas, 26, 2, 106, 35),
	      "menu and command bar on top, the canvas in the middle");
	CHECK(at(&p, &l, PANEL_TOOLS, 0, 2, 26, 3) &&
	          at(&p, &l, PANEL_VARIANTS, 0, 5, 26, 6) &&
	          at(&p, &l, PANEL_PROPS, 0, 11, 26, 11) &&
	          at(&p, &l, PANEL_COLOR, 0, 22, 26, 12) &&
	          at(&p, &l, PANEL_PALETTE, 0, 34, 26, 10),
	      "tools, sub tools, property, color and palette on the left");
	CHECK(at(&p, &l, PANEL_PREVIEW, 132, 2, 28, 12) &&
	          at(&p, &l, PANEL_LAYERS, 132, 14, 28, 12) &&
	          at(&p, &l, PANEL_ANIMS, 132, 26, 28, 18) &&
	          at(&p, &l, PANEL_TIMELINE, 26, 37, 106, 7),
	      "preview, layers and animations on the right, the timeline below");
	CHECK(is(layout_body(&p, 0), 1, 3, 24, 2),
	      "a body goes under its tabs, a letter in from each side");
	layout_place(&l, 50, 14, &p);
	CHECK(p.canvas.w == LAYOUT_MIN_W && p.canvas.h == LAYOUT_MIN_H &&
	          p.group[4].y + p.group[4].h == 13 && p.group[3].h == 2,
	      "a small window keeps room for the canvas, and every panel a row");
	layout_animate(&l);
	layout_place(&l, 160, 45, &p);
	CHECK(l.g[3].ntabs == 2 && at(&p, &l, PANEL_TIMELINE, 26, 32, 102, 12),
	      "the animate workspace has a bigger timeline");
}

static void test_save(void) {
	struct layout l, back;
	struct drop d = {DROP_FLOAT, 0, 0, 0, 40, 9};

	layout_draw(&l);
	CHECK(reread(&l, &back) == 0 && !memcmp(&l, &back, sizeof(l)),
	      "a layout is saved and comes back the same");
	layout_move(&l, PANEL_PREVIEW, &d);
	l.g[l.ngroups - 1].w = 31;
	l.left = 30;
	layout_bar_toggle(&l, ACT_LAYER_NEW);
	d = (struct drop){DROP_TAB, 3, 0, 0, 0, 0};
	layout_move(&l, PANEL_PALETTE, &d);
	CHECK(l.g[3].ntabs == 2 && layout_ok(&l) == 0 && reread(&l, &back) == 0 &&
	          !memcmp(&l, &back, sizeof(l)),
	      "also with a floating panel, two tabs and other buttons");
	for (int i = l.nbar; i < LAYOUT_BAR_MAX; i++)
		layout_bar_toggle(&l, LAYOUT_SEP);
	CHECK(l.nbar == LAYOUT_BAR_MAX && reread(&l, &back) == 0 &&
	          !memcmp(&l, &back, sizeof(l)),
	      "a full command bar fits in the settings");
}

static void test_bad(void) {
	struct layout l;

	CHECK(read_one(&l, "group", "left 3 0 tools") == 0 && l.ngroups == 1 &&
	          read_one(&l, "group", "float 1 2 30 10 1 tools layers") == 0 &&
	          l.g[0].w == 30 && l.g[0].tabs[1] == PANEL_LAYERS,
	      "a group reads");
	CHECK(read_one(&l, "group", "middle 3 0 tools") == -2 &&
	          read_one(&l, "group", "left 3 0") == -2 &&
	          read_one(&l, "group", "left 3 0 brushes") == -2 &&
	          read_one(&l, "group", "left x 0 tools") == -2 &&
	          read_one(&l, "group", "left 1000 0 tools") == -2 &&
	          read_one(&l, "group", "float 1 2 3 0 tools") == -2 &&
	          read_one(&l, "left", "12x") == -2 &&
	          read_one(&l, "bar", "undo jump") == -2 &&
	          read_one(&l, "width", "3") == -2,
	      "bad values are refused");
	memset(&l, 0, sizeof(l));
	layout_read(&l, "group", "left 3 0 tools tools");
	CHECK(layout_ok(&l) == -2, "a panel in two places is refused");
	memset(&l, 0, sizeof(l));
	layout_read(&l, "group", "left 3 1 tools");
	CHECK(layout_ok(&l) == -2, "so is a tab that is not there");
	memset(&l, 0, sizeof(l));
	layout_read(&l, "group", "left 3 0 tools");
	CHECK(layout_ok(&l) == 0 && l.ngroups == 2 && l.g[1].dock == DOCK_RIGHT &&
	          l.g[1].ntabs == PANEL_COUNT - 1 && l.g[1].active == 0,
	      "the panels left out come back on the right, as tabs");
	layout_draw(&l);
	l.g[5].ntabs = 1;
	CHECK(layout_ok(&l) == 0 && l.ngroups == 9 && l.g[7].ntabs == 2 &&
	          l.g[7].tabs[1] == PANEL_REFS && l.g[7].dock == DOCK_RIGHT,
	      "a new panel joins the last group on the right");
}

static void test_drag(void) {
	struct layout l;
	struct place p;
	struct drop d;
	int t;

	layout_draw(&l);
	layout_place(&l, 160, 45, &p);
	CHECK(layout_drop_at(&l, &p, PANEL_LAYERS, 140, 2, &d) == DROP_TAB &&
	          layout_move(&l, PANEL_LAYERS, &d) == 0 &&
	          layout_panel(&l, PANEL_LAYERS, &t) == 5 && t == 2 &&
	          l.g[5].active == 2 && l.ngroups == 8,
	      "a tab dropped on other tabs joins them");
	layout_place(&l, 160, 45, &p);
	CHECK(layout_drop_at(&l, &p, PANEL_TIMELINE, 70, 15, &d) == DROP_FLOAT &&
	          layout_move(&l, PANEL_TIMELINE, &d) == 0 &&
	          l.g[l.ngroups - 1].dock == DOCK_FLOAT &&
	          l.g[l.ngroups - 1].x == 58,
	      "dropped on the canvas it floats");
	layout_place(&l, 160, 45, &p);
	CHECK(p.canvas.h == 42 && p.dock[DOCK_BOTTOM].h == 0,
	      "and an empty dock gives its room to the canvas");
	CHECK(layout_drop_at(&l, &p, PANEL_COLOR, 5, 4, &d) == DROP_DOCK &&
	          d.dock == DOCK_LEFT && d.at == 1 &&
	          layout_move(&l, PANEL_COLOR, &d) == 0 &&
	          layout_panel(&l, PANEL_COLOR, NULL) == 1,
	      "dropped on the lower half of a panel it goes below");
	layout_place(&l, 160, 45, &p);
	CHECK(layout_drop_at(&l, &p, PANEL_TIMELINE, 60, 16, &d) == DROP_NONE &&
	          layout_drop_at(&l, &p, PANEL_TOOLS, 5, 2, &d) == DROP_NONE,
	      "on its own group there is nothing to do");
	CHECK(layout_drop_at(&l, &p, PANEL_TIMELINE, 80, 42, &d) == DROP_DOCK &&
	          d.dock == DOCK_BOTTOM &&
	          layout_move(&l, PANEL_TIMELINE, &d) == 0 &&
	          layout_panel(&l, PANEL_TIMELINE, NULL) == l.ngroups - 1 &&
	          l.g[l.ngroups - 1].dock == DOCK_BOTTOM,
	      "near the bottom of the canvas it docks below");
	layout_place(&l, 160, 45, &p);
	CHECK(layout_drop_at(&l, &p, PANEL_PREVIEW, 0, 0, &d) == DROP_NONE &&
	          layout_move(&l, PANEL_PREVIEW, &d) == -2,
	      "on the menu it is not dropped");
}

static void test_resize(void) {
	struct layout l;
	struct place p;
	struct drop d = {DROP_FLOAT, 0, 0, 0, 10, 10};

	layout_draw(&l);
	layout_place(&l, 160, 45, &p);
	CHECK(layout_resize(&l, &p, EDGE_LEFT, 30, 20) == 0 && l.left == 30 &&
	          layout_resize(&l, &p, EDGE_RIGHT, 120, 20) == 0 &&
	          l.right == 39 &&
	          layout_resize(&l, &p, EDGE_BOTTOM, 50, 30) == 0 && l.bottom == 13,
	      "docks are resized from the line next to the canvas");
	CHECK(layout_resize(&l, &p, EDGE_GROUP + 2, 3, 14) == 0 &&
	          l.g[2].size == 4 &&
	          layout_resize(&l, &p, EDGE_GROUP + 2, 3, 9) == 0 &&
	          l.g[2].size == 2,
	      "a panel is resized from its last row");
	CHECK(layout_resize(&l, &p, EDGE_CORNER + 2, 3, 9) == -2 &&
	          layout_resize(&l, &p, 99, 3, 9) == -2,
	      "only floating panels have a corner");
	layout_move(&l, PANEL_PREVIEW, &d);
	layout_place(&l, 160, 45, &p);
	CHECK(layout_resize(&l, &p, EDGE_CORNER + l.ngroups - 1, 49, 21) == 0 &&
	          l.g[l.ngroups - 1].w == 40 && l.g[l.ngroups - 1].h == 12,
	      "a floating one from its corner");
}

static void test_bar(void) {
	struct layout l;
	int n;

	layout_draw(&l);
	n = l.nbar;
	CHECK(layout_bar_toggle(&l, ACT_UNDO) == 0 && l.nbar == n - 1 &&
	          l.bar[4] == ACT_REDO,
	      "a button is taken off the command bar");
	CHECK(layout_bar_toggle(&l, ACT_UNDO) == 0 && l.bar[l.nbar - 1] == ACT_UNDO,
	      "and put back at the end");
	CHECK(layout_bar_toggle(&l, ACT_COUNT + 1) == -2, "not an unknown one");
}

int main(void) {
	test_place();
	test_save();
	test_bad();
	test_drag();
	test_resize();
	test_bar();
	return test_summary();
}
