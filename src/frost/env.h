#ifndef TESSEL_FROST_ENV_H
#define TESSEL_FROST_ENV_H

#include <stddef.h>

int env_settings(char *out, size_t n);
int env_settings_dir(char *out, size_t n);
int env_theme(char *out, size_t n);

#endif
