#ifndef TESSEL_IMPORT_H
#define TESSEL_IMPORT_H

#include <stdint.h>

#include "decode.h"
#include "doc.h"

#define IMPORT_SLOTS 1024
#define IMPORT_CELLS_MAX (1u << 24)
#define IMPORT_PALCHG_MAX (1u << 20)

enum import_why {
	IMPORT_OK,
	IMPORT_COLORS,
	IMPORT_SIZE,
	IMPORT_BROKEN,
	IMPORT_OPACITY,
	IMPORT_BLEND,
	IMPORT_ORDER,
	IMPORT_EXTERNAL
};

struct import_pal {
	uint32_t key[IMPORT_SLOTS];
	uint8_t val[IMPORT_SLOTS];
	uint32_t argb[TTOAP_PALETTE_MAX];
	int n;
};

void import_pal_init(struct import_pal *m);
int import_pal_add(struct import_pal *m, uint32_t c);
int import_pal_get(const struct import_pal *m, uint32_t c);
void import_pal_order(struct import_pal *out, const uint32_t *seed, int nseed,
                      const struct import_pal *used, uint8_t *remap);
void import_pal_doc(const struct import_pal *m, struct doc *d);
int import_image(const struct image *im, int cw, int ch, const char *layer,
                 const char *anim, struct doc **out, int *why);
int import_cel(struct doc *d, int f, int l, const uint8_t *px, size_t stride,
               struct rect r);
void import_name(const char *path, char *out, size_t n);
void import_clean(const char *s, size_t len, char *out, size_t n);
int import_is_toa(const void *data, size_t len);
int import_toa(const void *data, size_t len, const char *layer,
               struct doc **out, int *why, char *err);

#endif
