#ifndef TESSEL_THEME_H
#define TESSEL_THEME_H

#include <stdint.h>
#include <tundra/conf.h>

#include "doc.h"

#define THEME_MAX TCONF_ITEMS_MAX

enum theme_err { THEME_SYNTAX = 1, THEME_BLOCK, THEME_COLOR, THEME_TWICE };

struct theme_color {
	char name[TCONF_NAME_MAX];
	uint32_t argb;
};

struct theme {
	int n;
	struct theme_color c[THEME_MAX];
	uint16_t sorted[THEME_MAX];
	int err, err_line;
	char err_text[96];
};

struct theme *theme_new(void);
int theme_parse(struct theme *t, const char *text, size_t len);
uint32_t theme_get(const struct theme *t, const char *name, uint32_t fallback);
uint32_t theme_resolve(const struct theme *t, const struct doc_color *c);
void theme_palette(const struct theme *t, const struct doc *d, int f,
                   uint32_t *argb);
int theme_picks(const struct theme *t, int *idx, int max);
void theme_pick(const struct theme *t, int i, struct doc_color *c);

#endif
