#ifndef TESSEL_GIF_H
#define TESSEL_GIF_H

#include <stddef.h>
#include <stdint.h>

#include "bytes.h"

struct gif {
	struct bytes out;
	int w, h, global, bits;
};

int gif_begin(struct gif *g, int w, int h, const uint32_t *pal, int npal,
              int loop);
int gif_frame(struct gif *g, const uint8_t *idx, const uint32_t *pal, int npal,
              int transparent, int ms);
int gif_end(struct gif *g, void **out, size_t *len);
void gif_free(struct gif *g);

#endif
