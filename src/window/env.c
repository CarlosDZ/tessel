#include <SDL3/SDL.h>
#include <stdio.h>
#include <string.h>

#include "env.h"

static int env_fit(int k, size_t n) { return k < 0 || (size_t)k >= n ? -1 : 0; }

int env_settings_dir(char *out, size_t n) {
#ifdef _WIN32
	const char *d = SDL_getenv("APPDATA");

	if (d && d[0])
		return env_fit(snprintf(out, n, "%s\\Tessel", d), n);
	return -1;
#else
	const char *x = SDL_getenv("XDG_CONFIG_HOME"), *h = SDL_getenv("HOME");

	if (x && x[0] == '/')
		return env_fit(snprintf(out, n, "%s/tessel", x), n);
	if (h && h[0] == '/')
		return env_fit(snprintf(out, n, "%s/.config/tessel", h), n);
	return -1;
#endif
}

static int env_in_dir(char *out, size_t n, const char *name) {
	char dir[4096];

	if (env_settings_dir(dir, sizeof(dir)) < 0)
		return -1;
	return env_fit(snprintf(out, n, "%s%c%s", dir, ENV_SEP, name), n);
}

int env_settings(char *out, size_t n) { return env_in_dir(out, n, "settings"); }

int env_theme(char *out, size_t n) { return env_in_dir(out, n, "theme"); }

const char *env_base(const char *path) {
	const char *b = path;

	for (const char *p = path; *p; p++)
		if (*p == '/' || *p == ENV_SEP)
			b = p + 1;
	return b;
}
