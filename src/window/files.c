#include <SDL3/SDL.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef _WIN32
#include <sys/stat.h>
#endif

#include "files.h"

int files_read(const char *path, size_t max, char **out, size_t *len) {
	SDL_PathInfo info;
	SDL_IOStream *io;
	size_t got = 0;
	char *p;

	if (!SDL_GetPathInfo(path, &info))
		return FILES_MISSING;
	if (info.type != SDL_PATHTYPE_FILE || info.size > max) {
		SDL_SetError("%s",
		             strerror(info.type == SDL_PATHTYPE_FILE ? EFBIG : EISDIR));
		return FILES_FAIL;
	}
	if (!(io = SDL_IOFromFile(path, "rb")))
		return FILES_FAIL;
	if (!(p = malloc((size_t)info.size + 1))) {
		SDL_CloseIO(io);
		SDL_OutOfMemory();
		return FILES_FAIL;
	}
	while (got < (size_t)info.size) {
		size_t k = SDL_ReadIO(io, p + got, (size_t)info.size - got);

		if (!k)
			break;
		got += k;
	}
	if (SDL_GetIOStatus(io) == SDL_IO_STATUS_ERROR) {
		free(p);
		SDL_CloseIO(io);
		return FILES_FAIL;
	}
	SDL_CloseIO(io);
	p[got] = 0;
	*out = p;
	*len = got;
	return FILES_OK;
}

static void files_keep_mode(const char *path, const char *tmp) {
#ifndef _WIN32
	struct stat st;

	if (!stat(path, &st))
		chmod(tmp, st.st_mode & 07777);
#else
	(void)path;
	(void)tmp;
#endif
}

int files_write(const char *path, const void *p, size_t n) {
	size_t len = strlen(path);
	char *tmp = malloc(len + 24);
	SDL_IOStream *io;
	int ok;

	if (!tmp) {
		SDL_OutOfMemory();
		return -1;
	}
	snprintf(tmp, len + 24, "%s.%08x.tmp", path,
	         (unsigned)(SDL_GetTicksNS() & 0xffffffffu));
	if (!(io = SDL_IOFromFile(tmp, "wb"))) {
		free(tmp);
		return -1;
	}
	ok = SDL_WriteIO(io, p, n) == n && SDL_FlushIO(io);
	ok = SDL_CloseIO(io) && ok;
	if (ok) {
		files_keep_mode(path, tmp);
		ok = SDL_RenamePath(tmp, path);
	}
	if (!ok) {
		char why[256];

		snprintf(why, sizeof(why), "%s", SDL_GetError());
		SDL_RemovePath(tmp);
		SDL_SetError("%s", why);
	}
	free(tmp);
	return ok ? 0 : -1;
}

int files_mkdir(const char *dir) {
	SDL_PathInfo info;

	if (SDL_GetPathInfo(dir, &info) && info.type == SDL_PATHTYPE_DIRECTORY)
		return 0;
	return SDL_CreateDirectory(dir) ? 0 : -1;
}
