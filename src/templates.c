#include "templates.h"

const struct template_hole templates_tundra[] = {
    {1904, 1024, 0, {{0, 0}}},        {470, 1024, 1, {{2, 0}}},
    {1266, 164, 1, {{1, 1}}},         {948, 508, 1, {{3, 0}}},
    {948, 250, 1, {{1, 2}}},          {709, 379, 1, {{3, 1}}},
    {1426, 121, 2, {{3, 1}, {4, 1}}}, {565, 405, 3, {{1, 3}, {1, 4}, {1, 5}}},
    {630, 336, 1, {{5, 0}}},          {1904, 164, 2, {{5, 0}, {6, 0}}},
    {629, 164, 1, {{2, 3}}},          {470, 250, 1, {{5, 1}}},
    {1426, 250, 1, {{5, 1}}},         {1025, 229, 1, {{4, 2}}},
    {183, 405, 1, {{2, 4}}},
};

const int templates_ntundra =
    (int)(sizeof(templates_tundra) / sizeof(templates_tundra[0]));

const int templates_common[][2] = {
    {16, 16}, {24, 24},   {32, 32},   {48, 48},   {64, 64},
    {96, 96}, {128, 128}, {256, 256}, {320, 180}, {640, 360},
};

const int templates_ncommon =
    (int)(sizeof(templates_common) / sizeof(templates_common[0]));

void templates_scaled(const struct template_hole *t, int scale, int *w,
                      int *h) {
	scale = scale < 1 ? 1 : scale;
	*w = t->w / scale > 0 ? t->w / scale : 1;
	*h = t->h / scale > 0 ? t->h / scale : 1;
}
