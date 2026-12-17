#ifndef TESSEL_TEMPLATES_H
#define TESSEL_TEMPLATES_H

#define TEMPLATE_SCALE 3
#define TEMPLATE_SCALE_MAX 8
#define TEMPLATE_LAYOUTS 3

enum template_group {
	TEMPLATE_MINE,
	TEMPLATE_TUNDRA,
	TEMPLATE_COMMON,
	TEMPLATE_GROUPS
};

struct template_hole {
	int w, h;
	int n;
	unsigned char lay[TEMPLATE_LAYOUTS][2];
};

extern const struct template_hole templates_tundra[];
extern const int templates_ntundra;
extern const int templates_common[][2];
extern const int templates_ncommon;

void templates_scaled(const struct template_hole *t, int scale, int *w, int *h);

#endif
