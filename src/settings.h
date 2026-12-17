#ifndef TESSEL_SETTINGS_H
#define TESSEL_SETTINGS_H

#include <stddef.h>

#include "keys.h"
#include "layout.h"

#define SETTINGS_WS_MAX 16

enum buttons { BUTTONS_ICONS, BUTTONS_LABELS, BUTTONS_BOTH };
enum under { UNDER_CHECKER, UNDER_TUNDRA, UNDER_COLOR };

enum settings_err {
	SETTINGS_SYNTAX = 1,
	SETTINGS_KEY,
	SETTINGS_VALUE,
	SETTINGS_CLASH
};

struct workspace {
	char name[DOC_LABEL + 1];
	struct layout lay;
};

struct settings {
	int lang;
	int pressure_size, pressure_density, tilt;
	int buttons;
	int grid, under;
	uint32_t under_argb;
	int nws, ws;
	struct workspace w[SETTINGS_WS_MAX];
	struct keymap keys;
	int err, err_line, err_act;
	char err_text[96];
};

void settings_init(struct settings *s);
void settings_workspaces(struct settings *s, const struct text *t);
int settings_read(struct settings *s, const char *text, size_t len);
size_t settings_write(const struct settings *s, char *out, size_t n);
int settings_ws_add(struct settings *s, int from, const char *name);
int settings_ws_del(struct settings *s, int i);
int settings_ws_name(struct settings *s, int i, const char *name);

#endif
