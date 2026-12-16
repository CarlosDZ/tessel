#include <stdio.h>

#include "cli.h"
#include "out.h"

#ifdef TESSEL_WINDOW
#include <SDL3/SDL_main.h>
#endif

int main(int argc, char **argv) {
	struct cli c;
	switch (cli_parse(argc, argv, &c)) {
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
