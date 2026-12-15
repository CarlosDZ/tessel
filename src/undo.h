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
};

struct stash {
	struct doc_layer layer;
	int owned;
	int nframes, ncells;
	struct tile **cels[];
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
};

int act_tile(struct doc *d, uint32_t cel, uint32_t cell);
int act_op(struct doc *d, int kind, int a, int b, void *p, void *q);
void act_seal(struct doc *d);
void act_apply(struct doc *d, struct act *a);
void act_unapply(struct doc *d, struct act *a);
void act_free(struct act *a);
void stash_free(struct stash *s);

void doc_pend(struct doc *d, int f, int cell);
void doc_set_tile(struct doc *d, uint32_t cel, uint32_t cell, struct tile *t);
int doc_reserve_layers(struct doc *d, int n);
void doc_insert_layer(struct doc *d, int at, struct stash *s);
void doc_remove_layer(struct doc *d, int at, struct stash *s);
void doc_move_layer(struct doc *d, int from, int to);
void doc_touch_layer(struct doc *d, int l);
void sel_copy(struct doc_sel *dst, const struct doc_sel *src);
void sel_clear(struct doc_sel *s);

#endif
