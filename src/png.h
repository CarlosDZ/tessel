#ifndef TESSEL_PNG_H
#define TESSEL_PNG_H

#include <stddef.h>
#include <stdint.h>

#include "bytes.h"

struct png {
	struct bytes out;
	int w, h, depth, indexed;
	int frames, frame;
	uint32_t seq;
};

int png_begin(struct png *p, int w, int h, const uint32_t *pal, int npal,
              int frames, int plays);
int png_frame(struct png *p, const uint8_t *idx, const uint32_t *argb, int ms);
int png_end(struct png *p, void **out, size_t *len);
void png_free(struct png *p);

#endif
