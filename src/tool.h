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
	TOOL_WAND,
	TOOL_DITHER,
	TOOL_SHADE,
};

enum brush { BRUSH_SQUARE, BRUSH_ROUND, BRUSH_FLAT };

enum ev_kind { EV_DOWN, EV_MOVE, EV_UP, EV_CANCEL };

#define MOD_SHIFT 1

#define AXIS_PRESSURE 1
#define AXIS_TILT 2
#define PRESSURE_MAX 1000

#define SYM_X 1
#define SYM_Y 2

#define BRUSH_MAX 64

struct ev {
	enum ev_kind kind;
	int x, y;
	int button;
	unsigned mods;
	unsigned axes;
	int pressure;
	int tilt_x, tilt_y;
	int eraser;
};

struct journal {
	struct jentry {
		int frame, x, y, old;
	} *e;
	int n, cap;
};

struct tgroup {
	int n, cap;
	struct tmember {
		int frame, cell, r;
	} *m;
};

struct clip {
	int w, h;
	uint8_t *px;
};

struct ed {
	struct doc *doc;
	enum tool tool;
	int frame, layer;
	int color[2];
	int size;
	enum brush brush;
	int angle;
	int filled;
	int tilemode;
	int pixel_perfect;
	unsigned sym;
	int sym_x2, sym_y2;
	int pattern, density;
	int ramp;
	int pen_size, pen_density, pen_tilt;
	enum tool held;
	int erasing;

	int down, button, x0, y0, lx, ly;
	int moving, sx, sy;
	size_t mark;
	int dab, dots, nib_x, nib_y, alt, shade;
	int pp, pp_n, pp_ax, pp_ay, pp_bx, pp_by;
	struct journal jr[2];
	int jcur, jrec;
	uint8_t *touched;
	int *tg_of;
	struct tgroup *tg;
	int ntg, cap_tg;
	struct clip clip;
	char err[DOC_ERR];
};

void ed_init(struct ed *e, struct doc *d);
void ed_free(struct ed *e);
int ed_event(struct ed *e, const struct ev *ev);
int ed_undo(struct ed *e);
int ed_redo(struct ed *e);
int ed_ready(struct ed *e);
int ed_settle(struct ed *e, int rc);
int ed_tool(struct ed *e, enum tool t);
int ed_layer(struct ed *e, int l);
int ed_frame(struct ed *e, int f);

int ed_select_all(struct ed *e);
int ed_select_none(struct ed *e);
int ed_select_rect(struct ed *e, struct rect r);
int ed_drop(struct ed *e);
int ed_clear(struct ed *e);
int ed_flip(struct ed *e, int vertical);
int ed_rotate(struct ed *e, int clockwise);
int ed_cycle(struct ed *e, int ramp, int dir, int ms, const char *name);
int ed_pixel(struct ed *e, int x, int y, int v);
int ed_copy(struct ed *e);
int ed_cut(struct ed *e);
int ed_paste(struct ed *e, int x, int y);

int paint_plot(struct ed *e, int x, int y, int v);
int paint_point(struct ed *e, int x, int y, int v);
int paint_stamp(struct ed *e, int x, int y, int v);
int paint_tip(enum brush brush, int n, int vx, int vy, uint8_t *tip, int *ox,
              int *oy);
int tool_tip(const struct ed *e, uint8_t *tip, int *ox, int *oy);
int paint_dab(struct ed *e, int x, int y, int v);
int paint_line(struct ed *e, int x0, int y0, int x1, int y1, int v, int skip);
int paint_rect(struct ed *e, int x0, int y0, int x1, int y1, int v);
int paint_ellipse(struct ed *e, int x0, int y0, int x1, int y1, int v);
int paint_fill(struct ed *e, int x, int y, int v);
uint8_t *paint_region(struct ed *e, int x, int y, int clip);
int paint_replace(struct ed *e, int from, int to);
void paint_end(struct ed *e);

int sel_lift(struct ed *e);
int sel_place(struct ed *e, struct flt *f, struct rect r, struct mask *m);
int sel_inside(const struct doc *d, int x, int y);

#endif
