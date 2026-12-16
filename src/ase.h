#ifndef TESSEL_ASE_H
#define TESSEL_ASE_H

#include <stddef.h>

#include "doc.h"

#define ASE_CELLS_MAX (1u << 24)
#define ASE_TILESETS_BYTES (1u << 26)

int ase_is(const void *data, size_t len);
int ase_import(const void *data, size_t len, const char *layer,
               const char *anim, struct doc **out, int *why);

#endif
