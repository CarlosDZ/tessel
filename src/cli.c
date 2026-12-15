#include <string.h>

#include "cli.h"

enum cli_mode cli_parse(int argc, char **argv, struct cli *c) {
	c->file = NULL;
	if (argc == 2 && strcmp(argv[1], "--version") == 0)
		return CLI_VERSION;
	if (argc == 2 &&
	    (strcmp(argv[1], "--help") == 0 || strcmp(argv[1], "-h") == 0))
		return CLI_HELP;
	int i = 1;
	if (i < argc && strcmp(argv[i], "--") == 0)
		i++;
	else if (i < argc && argv[i][0] == '-')
		return CLI_USAGE;
	if (argc - i > 1 || (i < argc && argv[i][0] == '\0'))
		return CLI_USAGE;
	if (i == argc)
		return CLI_NEW;
	c->file = argv[i];
	return CLI_OPEN;
}

void cli_usage(FILE *f) {
	fprintf(f, "usage: tessel [file]\n"
	           "       tessel --version\n");
}

