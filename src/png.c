#include "png.h"

#include <zlib.h>

#define PNG_OUT_STEP 65536

static const uint8_t png_sig[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n'};
static const char png_ihdr[4] = {'I', 'H', 'D', 'R'};
static const char png_plte[4] = {'P', 'L', 'T', 'E'};
static const char png_trns[4] = {'t', 'R', 'N', 'S'};
static const char png_actl[4] = {'a', 'c', 'T', 'L'};
static const char png_fctl[4] = {'f', 'c', 'T', 'L'};
static const char png_idat[4] = {'I', 'D', 'A', 'T'};
static const char png_fdat[4] = {'f', 'd', 'A', 'T'};
static const char png_iend[4] = {'I', 'E', 'N', 'D'};

static size_t png_open(struct png *p, const char type[4]) {
	size_t at = p->out.n;

	bytes_be32(&p->out, 0);
	bytes_put(&p->out, type, 4);
	return at;
}

static void png_close(struct png *p, size_t at) {
	size_t n;

	if (p->out.failed)
		return;
	n = p->out.n - at - 8;
	if (n > 0x7fffffff) {
		p->out.failed = 1;
		return;
	}
	bytes_set_be32(p->out.p + at, (uint32_t)n);
	bytes_be32(&p->out, (uint32_t)crc32(crc32(0, NULL, 0), p->out.p + at + 4,
	                                    (uInt)(n + 4)));
}

static int png_deflate(struct png *p, z_stream *z, int flush) {
	int rc;

	do {
		uint8_t *d = bytes_grow(&p->out, PNG_OUT_STEP);

		if (!d)
			return -1;
		z->next_out = d;
		z->avail_out = PNG_OUT_STEP;
		rc = deflate(z, flush);
		p->out.n -= z->avail_out;
		if (rc == Z_STREAM_ERROR)
			return -1;
	} while (z->avail_out == 0 || (flush == Z_FINISH && rc != Z_STREAM_END));
	return 0;
}

static void png_row(const struct png *p, const uint8_t *idx,
                    const uint32_t *argb, uint8_t *row) {
	if (!p->indexed) {
		for (int x = 0; x < p->w; x++) {
			uint32_t c = argb[x];

			row[x * 4] = (uint8_t)(c >> 16);
			row[x * 4 + 1] = (uint8_t)(c >> 8);
			row[x * 4 + 2] = (uint8_t)c;
			row[x * 4 + 3] = (uint8_t)(c >> 24);
		}
		return;
	}
	if (p->depth == 8) {
		memcpy(row, idx, (size_t)p->w);
		return;
	}
	memset(row, 0, ((size_t)p->w * (size_t)p->depth + 7) / 8);
	for (int x = 0; x < p->w; x++) {
		int bit = x * p->depth;

		row[bit / 8] |= (uint8_t)(idx[x] << (8 - p->depth - bit % 8));
	}
}

static int png_data(struct png *p, const uint8_t *idx, const uint32_t *argb) {
	size_t rowb = p->indexed ? ((size_t)p->w * (size_t)p->depth + 7) / 8
	                         : (size_t)p->w * 4;
	uint8_t *row = malloc(rowb + 1);
	z_stream z;
	int rc = 0;

	memset(&z, 0, sizeof(z));
	if (!row || deflateInit(&z, Z_BEST_COMPRESSION) != Z_OK) {
		free(row);
		return -1;
	}
	for (int y = 0; y < p->h && rc == 0; y++) {
		row[0] = 0;
		png_row(p, idx ? idx + (size_t)y * (size_t)p->w : NULL,
		        argb ? argb + (size_t)y * (size_t)p->w : NULL, row + 1);
		z.next_in = row;
		z.avail_in = (uInt)(rowb + 1);
		rc = png_deflate(p, &z, y == p->h - 1 ? Z_FINISH : Z_NO_FLUSH);
	}
	deflateEnd(&z);
	free(row);
	return rc;
}

int png_begin(struct png *p, int w, int h, const uint32_t *pal, int npal,
              int frames, int plays) {
	size_t at;
	int last = -1;

	memset(p, 0, sizeof(*p));
	if (w < 1 || h < 1 || npal < 0 || npal > 256 || frames < 0)
		return -2;
	p->w = w;
	p->h = h;
	p->frames = frames;
	p->indexed = npal > 0;
	p->depth = !p->indexed  ? 8
	           : npal <= 2  ? 1
	           : npal <= 4  ? 2
	           : npal <= 16 ? 4
	                        : 8;
	bytes_put(&p->out, png_sig, sizeof(png_sig));
	at = png_open(p, png_ihdr);
	bytes_be32(&p->out, (uint32_t)w);
	bytes_be32(&p->out, (uint32_t)h);
	bytes_u8(&p->out, (unsigned)p->depth);
	bytes_u8(&p->out, p->indexed ? 3 : 6);
	bytes_u8(&p->out, 0);
	bytes_u8(&p->out, 0);
	bytes_u8(&p->out, 0);
	png_close(p, at);
	if (frames) {
		at = png_open(p, png_actl);
		bytes_be32(&p->out, (uint32_t)frames);
		bytes_be32(&p->out, (uint32_t)plays);
		png_close(p, at);
	}
	if (p->indexed) {
		at = png_open(p, png_plte);
		for (int i = 0; i < npal; i++) {
			bytes_u8(&p->out, pal[i] >> 16 & 0xff);
			bytes_u8(&p->out, pal[i] >> 8 & 0xff);
			bytes_u8(&p->out, pal[i] & 0xff);
			if (pal[i] >> 24 != 0xff)
				last = i;
		}
		png_close(p, at);
		if (last >= 0) {
			at = png_open(p, png_trns);
			for (int i = 0; i <= last; i++)
				bytes_u8(&p->out, pal[i] >> 24);
			png_close(p, at);
		}
	}
	return p->out.failed ? -1 : 0;
}

int png_frame(struct png *p, const uint8_t *idx, const uint32_t *argb, int ms) {
	size_t at;

	if ((p->indexed ? !idx : !argb) || p->frame >= (p->frames ? p->frames : 1))
		return -2;
	if (p->frames) {
		at = png_open(p, png_fctl);
		bytes_be32(&p->out, p->seq++);
		bytes_be32(&p->out, (uint32_t)p->w);
		bytes_be32(&p->out, (uint32_t)p->h);
		bytes_be32(&p->out, 0);
		bytes_be32(&p->out, 0);
		bytes_u8(&p->out, (unsigned)ms >> 8 & 0xff);
		bytes_u8(&p->out, (unsigned)ms & 0xff);
		bytes_u8(&p->out, 1000 >> 8);
		bytes_u8(&p->out, 1000 & 0xff);
		bytes_u8(&p->out, 0);
		bytes_u8(&p->out, 0);
		png_close(p, at);
	}
	if (p->frame == 0) {
		at = png_open(p, png_idat);
	} else {
		at = png_open(p, png_fdat);
		bytes_be32(&p->out, p->seq++);
	}
	if (p->out.failed || png_data(p, idx, argb) < 0)
		return -1;
	png_close(p, at);
	p->frame++;
	return p->out.failed ? -1 : 0;
}

int png_end(struct png *p, void **out, size_t *len) {
	size_t at;

	*out = NULL;
	*len = 0;
	if (p->frame != (p->frames ? p->frames : 1))
		return -2;
	at = png_open(p, png_iend);
	png_close(p, at);
	if (p->out.failed)
		return -1;
	*out = p->out.p;
	*len = p->out.n;
	memset(&p->out, 0, sizeof(p->out));
	return 0;
}

void png_free(struct png *p) { bytes_free(&p->out); }
