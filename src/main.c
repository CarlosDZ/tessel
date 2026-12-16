#include <stdio.h>

#include "cli.h"
#include "out.h"

#ifdef TESSEL_WINDOW
#include <SDL3/SDL_main.h>
#endif

#ifdef _WIN32
#include <windows.h>

static int main_missing(DWORD which) {
	HANDLE h = GetStdHandle(which);

	return h == NULL || h == INVALID_HANDLE_VALUE;
}

static void main_console(void) {
	int out = main_missing(STD_OUTPUT_HANDLE),
	    err = main_missing(STD_ERROR_HANDLE);

	if ((!out && !err) || !AttachConsole(ATTACH_PARENT_PROCESS))
		return;
	if (out && freopen("CONOUT$", "w", stdout))
		setvbuf(stdout, NULL, _IONBF, 0);
	if (err && freopen("CONOUT$", "w", stderr))
		setvbuf(stderr, NULL, _IONBF, 0);
}
#else
static void main_console(void) {}
#endif

int main(int argc, char **argv) {
	struct cli c;
	enum cli_mode mode = cli_parse(argc, argv, &c);

	if (mode != CLI_NEW && mode != CLI_OPEN)
		main_console();
	switch (mode) {
	case CLI_VERSION:
		printf("tessel %s\n", TESSEL_VERSION);
		return 0;
	case CLI_HELP:
		cli_usage(stdout);
		return 0;
	case CLI_USAGE:
		cli_usage(stderr);
		return 2;
	case CLI_NEW:
	case CLI_OPEN:
		break;
	}
	return out_run(c.file);
}
