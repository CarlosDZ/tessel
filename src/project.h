#ifndef TESSEL_PROJECT_H
#define TESSEL_PROJECT_H

#include <stddef.h>

#include "doc.h"

int project_load(const void *buf, size_t len, struct doc **out, char *err);
int project_save(const struct doc *d, void **buf, size_t *len, char *err);
int project_build(const struct doc *d, void **toa, size_t *len, char *err);

#endif
