#ifndef TESSEL_CLI_H
#define TESSEL_CLI_H

#include <stdio.h>

enum cli_mode { CLI_NEW, CLI_OPEN, CLI_VERSION, CLI_HELP, CLI_USAGE };

struct cli {
	const char *file;
};

enum cli_mode cli_parse(int argc, char **argv, struct cli *c);
void cli_usage(FILE *f);

#endif

