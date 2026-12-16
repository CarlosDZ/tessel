#ifndef TESSEL_DOC_H
#define TESSEL_DOC_H

#include <stddef.h>
#include <stdint.h>
#include <tundra/toa.h>

#include "tile.h"

#define DOC_HIDDEN TTOAP_HIDDEN
#define DOC_LOCKED TTOAP_LOCKED
#define DOC_LABEL TTOAP_LABEL_MAX
#define DOC_ERR TTOA_ERR_MAX
#define DOC_HISTORY 500
#define DOC_FRAME_MS 100

struct rect {
	int x, y, w, h;
};

struct doc_color {
	struct ttoa_color c;
	char name[TTOA_NAME_MAX + 1];
};

struct doc_palchg {
	int entry;
	struct doc_color color;
};

struct doc_frame {
	int duration;
	int npal, cap_pal;
	struct doc_palchg *pal;
};

struct doc_anim {
	char name[TTOA_NAME_MAX + 1];
	int loop;
	int first, n;
};

struct doc_ramp {
	char name[DOC_LABEL + 1];
	int n;
	uint8_t entries[TTOAP_PALETTE_MAX];
};

struct doc_layer {
	char name[DOC_LABEL + 1];
	unsigned flags;
};

struct snap {
	uint32_t refs;
	int n;
	struct tile *t[];
};

struct mask {
	uint32_t refs;
	int w, h;
	uint8_t m[];
};

struct flt {
	uint32_t refs;
	int frame, layer;
	struct rect src;
	struct mask *srcmask;
	struct snap *base;
	int w, h;
	uint8_t px[];
};

struct doc_sel {
	int on;
	struct rect r;
	struct mask *mask;
	struct flt *flt;
};

struct act;

struct hist {
	struct act **acts;
	int n, pos, cap, max;
	uint32_t serial, base;
};

struct doc {
	int w, h, cols, rows, ncells;
	int npal;
	struct doc_color pal[TTOAP_PALETTE_MAX];
	int nlayers, cap_layers;
	struct doc_layer *layers;
	int nframes, cap_frames;
	struct doc_frame *frames;
	int nanims, cap_anims;
	struct doc_anim *anims;
	int nramps, cap_ramps;
	struct doc_ramp *ramps;
	int nrefs, cap_refs;
	char **refs;
	struct tile ***cel;
	struct tclasses classes;
	struct tclass **merged;
	uint8_t *orient;
	uint8_t *pend;
	uint32_t *pendq;
	size_t npend, cap_pend;
	int stale;
	struct rect *dirty;
	uint8_t pal_dirty[TTOAP_PALETTE_MAX / 8];
	struct doc_sel sel;
	struct act *act;
	struct hist hist;
	char err[DOC_ERR];
};

int doc_new(struct doc **out, int w, int h, const struct doc_color *pal,
            int npal, const char *layer);
int doc_alloc(struct doc **out, int w, int h, int nlayers, int nframes);
void doc_free(struct doc *d);

static inline struct tile **doc_cel(const struct doc *d, int f, int l) {
	return d->cel[(size_t)f * (size_t)d->nlayers + (size_t)l];
}

int doc_get(const struct doc *d, int f, int l, int x, int y);
int doc_pixel(const struct doc *d, int f, int x, int y);
void doc_render(const struct doc *d, int f, struct rect r, uint8_t *out,
                size_t stride);
int doc_tiles(const struct doc *d);
int doc_editable(const struct doc *d, int l);

int doc_put(struct doc *d, int f, int l, int x, int y, int v);
int doc_put_tile(struct doc *d, int f, int l, int cell, const uint8_t *px);
int doc_flush(struct doc *d);
void doc_touch_all(struct doc *d);
int doc_take_dirty(struct doc *d, int f, struct rect *r);
int doc_take_pal(struct doc *d, uint8_t *bits);

int doc_begin(struct doc *d);
int doc_end(struct doc *d);
int doc_revert(struct doc *d);
size_t doc_mark(struct doc *d);
int doc_revert_to(struct doc *d, size_t mark);
void doc_cancel(struct doc *d);
int doc_undo(struct doc *d);
int doc_redo(struct doc *d);
void doc_history(struct doc *d, int max);
uint32_t doc_version(const struct doc *d);

int doc_layer_add(struct doc *d, int at, const char *name);
int doc_layer_dup(struct doc *d, int l, const char *name);
int doc_layer_del(struct doc *d, int l);
int doc_layer_move(struct doc *d, int from, int to);
int doc_layer_name(struct doc *d, int l, const char *name);
int doc_ref_add(struct doc *d, const char *path);
int doc_ref_del(struct doc *d, int k);
int doc_ref_find(const struct doc *d, const char *path);
int doc_layer_merge(struct doc *d, int l);
int doc_layer_flags(struct doc *d, int l, unsigned flags);

int doc_pal_set(struct doc *d, int entry, const struct doc_color *c);
int doc_pal_add(struct doc *d, const struct doc_color *c);

int doc_ramp_set(struct doc *d, int i, const struct doc_ramp *r);
int doc_ramp_del(struct doc *d, int i);
int doc_ramp_find(const struct doc *d, int i, int v);
int doc_anim_cycle(struct doc *d, int ramp, int dir, int ms, const char *name);
int doc_anim_add(struct doc *d, int ai, const char *name);
int doc_anim_dup(struct doc *d, int ai, const char *name);
int doc_anim_del(struct doc *d, int ai);
int doc_anim_move(struct doc *d, int from, int to);
int doc_anim_set(struct doc *d, int ai, const char *name, int loop);
int doc_frames_copy(struct doc *d, int src, int n, int ai, int k);
int doc_frames_del(struct doc *d, int ai, int k, int n);
int doc_frame_move(struct doc *d, int ai, int from, int to);
int doc_frames_ms(struct doc *d, int f, int n, int ms);
int doc_frame_color(struct doc *d, int f, int entry, const struct doc_color *c);
int doc_anim_at(const struct doc *d, int ai, uint64_t ms);
void doc_frame_palette(const struct doc *d, int f, struct doc_color *out);

int doc_sel_set(struct doc *d, const struct doc_sel *s);
struct flt *flt_new(int w, int h);
void flt_unref(struct flt *f);
void snap_unref(struct snap *s);
struct mask *mask_new(int w, int h);
void mask_unref(struct mask *m);
int doc_sel_has(const struct doc_sel *s, int x, int y);

int doc_reserve_frames(struct doc *d, int n);
int doc_reserve_anims(struct doc *d);
int doc_reserve_ramps(struct doc *d);

int doc_label_ok(const char *s);
int doc_name_ok(const char *s);
int doc_color_ok(const struct doc_color *c);
void doc_color_norm(struct doc_color *c);
int doc_color_same(const struct doc_color *a, const struct doc_color *b);

#endif
