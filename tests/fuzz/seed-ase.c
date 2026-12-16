#include <stdio.h>

#include "asefile.h"

static int save(const char *dir, const char *name, struct af *b) {
	char path[4096];
	FILE *f;
	int rc;

	af_end(b);
	snprintf(path, sizeof(path), "%s/%s", dir, name);
	if (!(f = fopen(path, "wb")))
		return -1;
	rc = fwrite(b->p, 1, b->n, f) == b->n ? 0 : -1;
	rc |= fclose(f);
	free(b->p);
	return rc;
}

static int indexed(const char *dir) {
	static const uint32_t pal[4] = {0xff000000u, 0xffe01010u, 0xff10e010u,
	                                0xff1010e0u};
	static const struct af_tag tags[2] = {{0, 2, 2, 0, "walk"},
	                                      {1, 2, 1, 2, "hop"}};
	uint8_t back[16] = {1}, line[4] = {2, 0, 0, 3}, low[4] = {1, 1, 1, 1};
	struct af b;

	af_header(&b, 3, 4, 4, 8, 1, 0);
	af_frame(&b, 100);
	af_pal(&b, 4, pal);
	af_layer(&b, 1 | 2 | 8, 0, 0, 0, 255, "Back", 0);
	af_layer(&b, 1, 1, 0, 0, 255, "Group", 0);
	af_layer(&b, 1 | 2, 0, 1, 0, 255, "Line", 0);
	af_cel(&b, 0, 0, 0, 4, 4, back, 1);
	af_cel(&b, 2, 1, 1, 2, 2, line, 1);
	af_tags(&b, 2, tags);
	af_frame_end(&b);
	af_frame(&b, 150);
	af_link(&b, 0, 0);
	af_cel(&b, 2, -1, -1, 2, 2, line, 1);
	af_frame_end(&b);
	af_frame(&b, 200);
	af_cel_full(&b, 2, 2, 2, 255, 0, 2, 2, low, 1, 0);
	af_frame_end(&b);
	return save(dir, "indexed.aseprite", &b);
}

static int tilemap(const char *dir) {
	static const uint8_t rgb[6] = {63, 0, 0, 0, 63, 0};
	uint8_t px[2 * 2 * 3 * 4] = {0};
	uint32_t map[4] = {1, 2 | AF_XFLIP, 1 | AF_YFLIP, 2 | AF_DFLIP};
	struct af b;

	for (int i = 16; i < 48; i++)
		px[i] = (uint8_t)(i * 37);
	af_header(&b, 1, 5, 5, 32, 1, 0);
	af_frame(&b, 100);
	af_old_pal(&b, 0x0011, 1, 2, rgb);
	af_tileset(&b, 0, 3, 2, 2, px, 4);
	af_layer(&b, 1 | 2, 2, 0, 0, 255, "Map", 0);
	af_tilemap(&b, 0, 1, -1, 2, 2, map);
	af_frame_end(&b);
	return save(dir, "tilemap.aseprite", &b);
}

static int gray(const char *dir) {
	uint8_t px[6] = {0x40, 255, 0x90, 0, 0xff, 128};
	struct af b;

	af_header(&b, 2, 3, 1, 16, 1, 0);
	af_frame(&b, 0);
	af_layer(&b, 1 | 2, 0, 0, 0, 255, "Gray", 0);
	af_layer(&b, 1 | 2 | 64, 0, 0, 0, 90, "Ref", 0);
	af_cel(&b, 0, 0, 0, 3, 1, px, 2);
	af_frame_end(&b);
	af_frame(&b, 30);
	af_cel(&b, 0, 1, 0, 2, 1, px, 2);
	af_frame_end(&b);
	return save(dir, "gray.aseprite", &b);
}

int main(int argc, char **argv) {
	if (argc != 2) {
		fprintf(stderr, "usage: seed-ase dir\n");
		return 2;
	}
	if (indexed(argv[1]) < 0 || tilemap(argv[1]) < 0 || gray(argv[1]) < 0) {
		perror("seed-ase error");
		return 1;
	}
	return 0;
}
