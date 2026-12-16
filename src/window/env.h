#ifndef TESSEL_WINDOW_ENV_H
#define TESSEL_WINDOW_ENV_H

#include <stddef.h>

#ifdef _WIN32
#define ENV_SEP '\\'
#else
#define ENV_SEP '/'
#endif

int env_settings_dir(char *out, size_t n);
int env_settings(char *out, size_t n);
int env_theme(char *out, size_t n);
const char *env_base(const char *path);

#endif
