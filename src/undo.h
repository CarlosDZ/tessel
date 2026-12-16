#ifndef TESSEL_UNDO_H
#define TESSEL_UNDO_H

#include "doc.h"

enum op_kind {
	OP_TILE,
	OP_LAYER_IN,
	OP_LAYER_OUT,
	OP_LAYER_MOVE,
	OP_LAYER_NAME,
	OP_PAL,
	OP_NPAL,
	OP_SEL,
	OP_RAMP,
	OP_ANIM_IN,
	OP_ANIM_OUT,
	OP_FRAMES_IN,
	OP_FRAMES_OUT,
	OP_ANIM_MOVE,
	OP_FRAME_MOVE,
	OP_ANIM_META,
	OP_FRAME_MS,
	OP_FRAME_PAL,
	OP_REF_IN,
	OP_REF_OUT,
};

struct stash {
	struct doc_layer layer;
	int owned;
	int nframes, ncells;
	struct tile **cels[];
};

struct astash {
	struct doc_anim anim;
	int owned;
	int n, nlayers, ncells;
	struct doc_frame *frames;
	struct tile ***cels;
};

struct op {
	int kind;
	int a, b;
	void *p, *q;
};

struct act {
	struct op *ops;
	size_t n, cap;
	size_t sealed;
	uint32_t *seen;
	uint32_t seen_cap, seen_n;
	uint32_t serial;
};

int act_tile(struct doc *d, uint32_t cel, uint32_t cell);
int act_op(struct doc *d, int kind, int a, int b, void *p, void *q);
void act_seal(struct doc *d);
void act_apply(struct doc *d, struct act *a);
void act_unapply(struct doc *d, struct act *a);
void act_free(struct act *a);
void stash_free(struct stash *s);
struct astash *astash_new(int n, int nlayers, int ncells);
void astash_free(struct astash *s);
int doc_step(struct doc *d, int kind, int a, int b, void *p, void *q);

void doc_pend(struct doc *d, int f, int cell);
void doc_set_tile(struct doc *d, uint32_t cel, uint32_t cell, struct tile *t);
int doc_reserve_layers(struct doc *d, int n);
void doc_insert_layer(struct doc *d, int at, struct stash *s);
void doc_remove_layer(struct doc *d, int at, struct stash *s);
void doc_move_layer(struct doc *d, int from, int to);
void doc_touch_layer(struct doc *d, int l);
void doc_insert_anim(struct doc *d, int ai, struct astash *s);
void doc_remove_anim(struct doc *d, int ai, struct astash *s);
void doc_insert_frames(struct doc *d, int ai, int k, struct astash *s);
void doc_remove_frames(struct doc *d, int ai, int k, struct astash *s);
void doc_move_frame(struct doc *d, int from, int to);
void doc_move_anim(struct doc *d, int from, int to);
void doc_anim_meta(struct doc *d, int ai, const struct doc_anim *a);
void doc_frame_pal_put(struct doc *d, int f, int entry,
                       const struct doc_color *c);
int doc_frame_ripple(struct doc *d, const struct doc_color *from,
                     const struct doc_color *to);
void doc_ref_put(struct doc *d, int k, char *path);
char *doc_ref_take(struct doc *d, int k);
void doc_ramp_put(struct doc *d, int i, const struct doc_ramp *from,
                  const struct doc_ramp *to);
void sel_copy(struct doc_sel *dst, const struct doc_sel *src);
void sel_clear(struct doc_sel *s);

#endif
