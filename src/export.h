#ifndef TESSEL_EXPORT_H
#define TESSEL_EXPORT_H

#include <stddef.h>

#include "doc.h"
#include "theme.h"

#define EXPORT_SCALE_MAX 16
#define EXPORT_SIDE_MAX 16384
#define EXPORT_PIXELS_MAX (1u << 26)
#define EXPORT_ALPHA_CUT 128

enum export_kind {
	EXPORT_PNG,
	EXPORT_SHEET,
	EXPORT_GIF,
	EXPORT_APNG,
	EXPORT_TOA,
	EXPORT_KINDS
};

struct export_opts {
	int kind;
	int frame, anim;
	int all, cols, scale;
	const struct theme *theme;
};

int export_build(const struct doc *d, const struct export_opts *o, void **out,
                 size_t *len, char *err);
const char *export_ext(int kind);

#endif
