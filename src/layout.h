#ifndef TESSEL_LAYOUT_H
#define TESSEL_LAYOUT_H

#include <stddef.h>

#include "doc.h"
#include "text.h"

enum panel {
	PANEL_TOOLS,
	PANEL_VARIANTS,
	PANEL_PROPS,
	PANEL_COLOR,
	PANEL_PALETTE,
	PANEL_PREVIEW,
	PANEL_LAYERS,
	PANEL_ANIMS,
	PANEL_TIMELINE,
	PANEL_REFS,
	PANEL_COUNT
};

enum dock { DOCK_LEFT, DOCK_RIGHT, DOCK_BOTTOM, DOCK_FLOAT };

#define LAYOUT_BAR_MAX 64
#define LAYOUT_SEP ACT_COUNT
#define LAYOUT_MIN_W 16
#define LAYOUT_MIN_H 6
#define LAYOUT_FLOAT_W 24
#define LAYOUT_FLOAT_H 10

struct group {
	int dock;
	int size;
	int x, y, w, h;
	int ntabs, active;
	int tabs[PANEL_COUNT];
};

struct layout {
	int left, right, bottom;
	int ngroups;
	struct group g[PANEL_COUNT];
	int nbar;
	int bar[LAYOUT_BAR_MAX];
};

struct place {
	int cols, rows;
	struct rect menu, bar, canvas, status;
	struct rect dock[3];
	struct rect group[PANEL_COUNT];
};

enum drop_kind { DROP_NONE, DROP_TAB, DROP_DOCK, DROP_FLOAT };

enum edge {
	EDGE_LEFT,
	EDGE_RIGHT,
	EDGE_BOTTOM,
	EDGE_GROUP,
	EDGE_CORNER = EDGE_GROUP + PANEL_COUNT
};

struct drop {
	int kind;
	int group, at;
	int dock;
	int x, y;
};

void layout_draw(struct layout *l);
void layout_animate(struct layout *l);
int layout_ok(struct layout *l);
int layout_panel(const struct layout *l, int panel, int *tab);
void layout_place(const struct layout *l, int cols, int rows, struct place *p);
struct rect layout_body(const struct place *p, int g);
int layout_drop_at(const struct layout *l, const struct place *p, int panel,
                   int x, int y, struct drop *d);
int layout_move(struct layout *l, int panel, const struct drop *d);
int layout_resize(struct layout *l, const struct place *p, int edge, int x,
                  int y);
int layout_bar_toggle(struct layout *l, int act);
int layout_bar_remove(struct layout *l, int i);
const char *layout_panel_name(int panel);
size_t layout_write(const struct layout *l, char *out, size_t n);
int layout_read(struct layout *l, const char *key, const char *value);

#endif
