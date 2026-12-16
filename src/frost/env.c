#include <stdio.h>
#include <stdlib.h>

#include "env.h"

static int env_fit(int k, size_t n) { return k < 0 || (size_t)k >= n ? -1 : 0; }

int env_settings_dir(char *out, size_t n) {
	const char *x = getenv("XDG_CONFIG_HOME"), *h = getenv("HOME");

	if (x && x[0] == '/')
		return env_fit(snprintf(out, n, "%s/tessel", x), n);
	if (h && h[0] == '/')
		return env_fit(snprintf(out, n, "%s/.config/tessel", h), n);
	return -1;
}

int env_settings(char *out, size_t n) {
	char dir[4096];

	if (env_settings_dir(dir, sizeof(dir)) < 0)
		return -1;
	return env_fit(snprintf(out, n, "%s/settings", dir), n);
}

int env_theme(char *out, size_t n) {
	const char *h = getenv("HOME");

	if (!h || h[0] != '/')
		return -1;
	return env_fit(snprintf(out, n, "%s/.config/tundra/theme", h), n);
}
