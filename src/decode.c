#include "decode.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define WUFFS_IMPLEMENTATION
#define WUFFS_CONFIG__STATIC_FUNCTIONS
#define WUFFS_CONFIG__MODULES
#define WUFFS_CONFIG__MODULE__BASE
#define WUFFS_CONFIG__MODULE__ADLER32
#define WUFFS_CONFIG__MODULE__CRC32
#define WUFFS_CONFIG__MODULE__DEFLATE
#define WUFFS_CONFIG__MODULE__ZLIB
#define WUFFS_CONFIG__MODULE__JPEG
#define WUFFS_CONFIG__MODULE__PNG
#include <wuffs-v0.4.c>

#define DECODE_PALETTE 1024

static const uint8_t decode_sig[8] = {0x89, 'P',  'N',  'G',
                                      '\r', '\n', 0x1a, '\n'};
static const char decode_plte[4] = {'P', 'L', 'T', 'E'};
static const char decode_idat[4] = {'I', 'D', 'A', 'T'};

int decode_png(const void *data, size_t len) {
	return len >= sizeof(decode_sig) &&
	       !memcmp(data, decode_sig, sizeof(decode_sig));
}

int decode_jpeg(const void *data, size_t len) {
	const uint8_t *p = data;

	return len >= 3 && p[0] == 0xff && p[1] == 0xd8 && p[2] == 0xff;
}

static wuffs_base__image_decoder *decode_new(const void *data, size_t len,
                                             void **dec) {
	if (decode_png(data, len)) {
		wuffs_png__decoder *png = wuffs_png__decoder__alloc();

		*dec = png;
		return png ? wuffs_png__decoder__upcast_as__wuffs_base__image_decoder(
		                 png)
		           : NULL;
	} else {
		wuffs_jpeg__decoder *jpeg = wuffs_jpeg__decoder__alloc();

		*dec = jpeg;
		return jpeg ? wuffs_jpeg__decoder__upcast_as__wuffs_base__image_decoder(
		                  jpeg)
		            : NULL;
	}
}

static int decode_colors(const uint8_t *p, size_t len) {
	size_t at = sizeof(decode_sig);

	while (len - at >= 12) {
		uint32_t n = (uint32_t)p[at] << 24 | (uint32_t)p[at + 1] << 16 |
		             (uint32_t)p[at + 2] << 8 | p[at + 3];

		if (!memcmp(p + at + 4, decode_plte, 4))
			return n % 3 || n / 3 > 256 || n == 0 ? -1 : (int)(n / 3);
		if (!memcmp(p + at + 4, decode_idat, 4) || n > len - at - 12)
			return -1;
		at += 12 + (size_t)n;
	}
	return -1;
}

static uint32_t decode_bgra(const uint8_t *b) {
	return (uint32_t)b[3] << 24 | (uint32_t)b[2] << 16 | (uint32_t)b[1] << 8 |
	       b[0];
}

static void decode_status(wuffs_base__status st, char *err) {
	snprintf(err, DECODE_ERR, "%s", st.repr[0] == '#' ? st.repr + 1 : st.repr);
}

int decode_image(const void *data, size_t len, struct image *im, char *err) {
	wuffs_base__io_buffer src =
	    wuffs_base__ptr_u8__reader((uint8_t *)data, len, true);
	wuffs_base__image_config ic = {0};
	wuffs_base__pixel_buffer pb = {0};
	wuffs_base__pixel_format pf;
	wuffs_base__status st;
	wuffs_base__image_decoder *dec;
	void *own = NULL;
	uint8_t *mem = NULL, *work = NULL;
	uint64_t wl;
	size_t npx, size;
	int indexed, rc = -2;

	memset(im, 0, sizeof(*im));
	err[0] = 0;
	if (!decode_png(data, len) && !decode_jpeg(data, len))
		return -2;
	if (!(dec = decode_new(data, len, &own))) {
		free(own);
		return -1;
	}
	st = wuffs_base__image_decoder__decode_image_config(dec, &ic, &src);
	if (!wuffs_base__status__is_ok(&st)) {
		decode_status(st, err);
		goto out;
	}
	im->w = (int)wuffs_base__pixel_config__width(&ic.pixcfg);
	im->h = (int)wuffs_base__pixel_config__height(&ic.pixcfg);
	if (im->w < 1 || im->h < 1 || im->w > DECODE_SIDE_MAX ||
	    im->h > DECODE_SIDE_MAX ||
	    (uint64_t)im->w * (uint64_t)im->h > DECODE_PIXELS_MAX)
		goto out;
	pf = wuffs_base__pixel_config__pixel_format(&ic.pixcfg);
	indexed = decode_png(data, len) &&
	          wuffs_base__pixel_format__is_indexed(&pf) &&
	          (im->npal = decode_colors(data, len)) > 0;
	if (!indexed)
		im->npal = 0;
	wuffs_base__pixel_config__set(
	    &ic.pixcfg,
	    indexed ? WUFFS_BASE__PIXEL_FORMAT__INDEXED__BGRA_NONPREMUL
	            : WUFFS_BASE__PIXEL_FORMAT__BGRA_NONPREMUL,
	    WUFFS_BASE__PIXEL_SUBSAMPLING__NONE, (uint32_t)im->w, (uint32_t)im->h);
	npx = (size_t)im->w * (size_t)im->h;
	size = indexed ? DECODE_PALETTE + npx : npx * 4;
	wl = wuffs_base__image_decoder__workbuf_len(dec).max_incl;
	if (wl > (uint64_t)SIZE_MAX / 2)
		goto out;
	mem = malloc(size);
	work = malloc(wl ? (size_t)wl : 1);
	if (!mem || !work) {
		rc = -1;
		goto out;
	}
	st = wuffs_base__pixel_buffer__set_from_slice(
	    &pb, &ic.pixcfg, wuffs_base__make_slice_u8(mem, size));
	if (wuffs_base__status__is_ok(&st))
		st = wuffs_base__image_decoder__decode_frame(
		    dec, &pb, &src, WUFFS_BASE__PIXEL_BLEND__SRC,
		    wuffs_base__make_slice_u8(work, (size_t)wl), NULL);
	if (!wuffs_base__status__is_ok(&st)) {
		decode_status(st, err);
		goto out;
	}
	if (indexed) {
		for (int i = 0; i < 256; i++)
			im->pal[i] = decode_bgra(mem + i * 4);
		im->idx = mem + DECODE_PALETTE;
	} else {
		im->argb = (uint32_t *)(void *)mem;
		for (size_t i = 0; i < npx; i++)
			im->argb[i] = decode_bgra(mem + i * 4);
	}
	im->mem = mem;
	mem = NULL;
	rc = 0;
out:
	free(mem);
	free(work);
	free(own);
	if (rc < 0) {
		im->w = im->h = im->npal = 0;
	}
	return rc;
}

int image_argb(struct image *im) {
	uint32_t *argb;
	size_t npx = (size_t)im->w * (size_t)im->h;

	if (!im->idx)
		return 0;
	if (!(argb = malloc(npx ? npx * sizeof(*argb) : 1)))
		return -1;
	for (size_t i = 0; i < npx; i++)
		argb[i] = im->pal[im->idx[i]];
	free(im->mem);
	im->mem = argb;
	im->argb = argb;
	im->idx = NULL;
	return 0;
}

void image_free(struct image *im) {
	free(im->mem);
	memset(im, 0, sizeof(*im));
}
