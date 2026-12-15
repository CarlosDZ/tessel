#ifndef TESSEL_TOOL_H
#define TESSEL_TOOL_H

#include "doc.h"

enum tool {
	TOOL_PENCIL,
	TOOL_ERASER,
	TOOL_LINE,
	TOOL_RECT,
	TOOL_ELLIPSE,
	TOOL_FILL,
	TOOL_PICK,
	TOOL_REPLACE,
	TOOL_SELECT,
};

enum ev_kind { EV_DOWN, EV_MOVE, EV_UP, EV_CANCEL };

#define MOD_SHIFT 1

#define BRUSH_MAX 64

struct ev {
	enum ev_kind kind;
	int x, y;
	int button;
	unsigned mods;
};

struct tgroup {
	int n, cap;
	struct tmember {
		int frame, cell, r;
	} *m;
};

struct ed {
	struct doc *doc;
	enum tool tool;
	int frame, layer;
	int color[2];
	int size;
	int round;
	int filled;
	int tilemode;

	int down, button, x0, y0, lx, ly;
	int moving, sx, sy;
	size_t mark;
	int *tg_of;
	struct tgroup *tg;
	int ntg, cap_tg;
	char err[DOC_ERR];
};

void ed_init(struct ed *e, struct doc *d);
void ed_free(struct ed *e);
int ed_event(struct ed *e, const struct ev *ev);
int ed_undo(struct ed *e);
int ed_redo(struct ed *e);
int ed_tool(struct ed *e, enum tool t);
int ed_layer(struct ed *e, int l);
int ed_frame(struct ed *e, int f);

int ed_select_all(struct ed *e);
int ed_select_none(struct ed *e);
int ed_drop(struct ed *e);
int ed_clear(struct ed *e);
int ed_flip(struct ed *e, int vertical);
int ed_rotate(struct ed *e, int clockwise);

int paint_plot(struct ed *e, int x, int y, int v);
int paint_stamp(struct ed *e, int x, int y, int v);
int paint_line(struct ed *e, int x0, int y0, int x1, int y1, int v, int skip);
int paint_rect(struct ed *e, int x0, int y0, int x1, int y1, int v);
int paint_ellipse(struct ed *e, int x0, int y0, int x1, int y1, int v);
int paint_fill(struct ed *e, int x, int y, int v);
int paint_replace(struct ed *e, int from, int to);
void paint_end(struct ed *e);

int sel_lift(struct ed *e);
int sel_place(struct ed *e, struct flt *f, struct rect r);
int sel_inside(const struct doc *d, int x, int y);

#endif
