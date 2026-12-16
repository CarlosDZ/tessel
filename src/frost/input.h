#ifndef TESSEL_FROST_INPUT_H
#define TESSEL_FROST_INPUT_H

#include <stddef.h>

#include "app.h"

#define INPUT_BUF 4096

enum in_kind { IN_KEY = 1, IN_POINTER, IN_PASTE, IN_CELL };

struct in_event {
	int kind;
	struct key key;
	struct pev pev;
	int cw, ch;
};

struct input {
	unsigned char buf[INPUT_BUF];
	size_t n, pos;
	int paste;
};

void input_init(struct input *in);
size_t input_feed(struct input *in, const void *p, size_t n);
int input_next(struct input *in, struct in_event *ev);
int input_waiting(const struct input *in);
int input_flush(struct input *in, struct in_event *ev);

#endif
