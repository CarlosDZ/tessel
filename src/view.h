#ifndef TESSEL_VIEW_H
#define TESSEL_VIEW_H

#include <stdint.h>

#include "doc.h"
#include "theme.h"

#define VIEW_ZONE_PX 65536

struct view {
	int w, h, cols, rows;
	int fresh;
	uint32_t *id;
	uint8_t *k;
	uint8_t *px;
	struct doc_color pal[TTOAP_PALETTE_MAX];
	uint8_t pal_dirty[TTOAP_PALETTE_MAX / 8];
	struct rect *zone;
	int nzone, cap_zone;
};

void view_init(struct view *v);
void view_free(struct view *v);
void view_reset(struct view *v);
int view_update(struct view *v, const struct doc *d, int f,
                const struct theme *other);
int view_pal_changed(const struct view *v, int entry);

#endif
