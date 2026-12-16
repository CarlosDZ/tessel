#ifndef TESSEL_WINDOW_FILES_H
#define TESSEL_WINDOW_FILES_H

#include <stddef.h>

#define FILES_MAX (1u << 30)

enum { FILES_OK, FILES_MISSING, FILES_FAIL };

int files_read(const char *path, size_t max, char **out, size_t *len);
int files_write(const char *path, const void *p, size_t n);
int files_mkdir(const char *dir);

#endif
