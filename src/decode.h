#ifndef TESSEL_DECODE_H
#define TESSEL_DECODE_H

#include <stddef.h>
#include <stdint.h>

#define DECODE_SIDE_MAX 16384
#define DECODE_PIXELS_MAX (1u << 26)
#define DECODE_ERR 96

struct image {
	int w, h;
	uint32_t *argb;
	uint8_t *idx;
	uint32_t pal[256];
	int npal;
	void *mem;
};

int decode_png(const void *data, size_t len);
int decode_jpeg(const void *data, size_t len);
int decode_image(const void *data, size_t len, struct image *im, char *err);
int image_argb(struct image *im);
void image_free(struct image *im);

#endif
