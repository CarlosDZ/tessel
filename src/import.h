#ifndef TESSEL_IMPORT_H
#define TESSEL_IMPORT_H

#include <stdint.h>

#include "decode.h"
#include "doc.h"

enum import_why { IMPORT_OK, IMPORT_COLORS, IMPORT_SIZE };

int import_image(const struct image *im, int cw, int ch, const char *layer,
                 const char *anim, struct doc **out, int *why);
int import_cel(struct doc *d, int f, int l, const uint8_t *px, size_t stride);
void import_name(const char *path, char *out, size_t n);

#endif
