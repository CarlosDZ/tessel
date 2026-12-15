#ifndef TESSEL_TEXT_H
#define TESSEL_TEXT_H

#include <stddef.h>

#include "text-ids.h"

struct text_lang {
	const char *code;
	const char *data;
	size_t len;
};

struct text {
	int lang;
	const char *s[TEXT_COUNT];
	char *pool;
	int err, err_line;
};

extern const char *const text_keys[TEXT_COUNT];
extern const int act_texts[ACT_COUNT];
extern const struct text_lang text_langs[];
extern const int text_nlangs;

int text_lang(const char *code);
int text_load(struct text *t, int lang);
void text_free(struct text *t);
const char *text_get(const struct text *t, int id);
int text_id(const char *key);
int text_name(int lang, char *out, size_t n);
size_t text_fill(char *out, size_t n, const char *tmpl, const char *const *args,
                 int nargs);

#endif
