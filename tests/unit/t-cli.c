#include <string.h>

#include "cli.c"
#include "test.h"

static struct cli c;

static enum cli_mode parse(char **argv) {
	int argc = 0;
	while (argv[argc])
		argc++;
	return cli_parse(argc, argv, &c);
}

int main(void) {
	char *none[] = {"tessel", NULL};
	CHECK(parse(none) == CLI_NEW && c.file == NULL,
	      "no arguments starts a new drawing");

	char *version[] = {"tessel", "--version", NULL};
	CHECK(parse(version) == CLI_VERSION, "--version");
	char *help[] = {"tessel", "-h", NULL};
	CHECK(parse(help) == CLI_HELP, "-h");
	char *longhelp[] = {"tessel", "--help", NULL};
	CHECK(parse(longhelp) == CLI_HELP, "--help");

	char *one[] = {"tessel", "cat.toap", NULL};
	CHECK(parse(one) == CLI_OPEN && strcmp(c.file, "cat.toap") == 0,
	      "a file opens it");
	char *dash[] = {"tessel", "--", "-cat.toap", NULL};
	CHECK(parse(dash) == CLI_OPEN && strcmp(c.file, "-cat.toap") == 0,
	      "-- ends the options");
	char *onlydash[] = {"tessel", "--", NULL};
	CHECK(parse(onlydash) == CLI_NEW, "-- alone starts a new drawing");

	char *two[] = {"tessel", "a.toap", "b.toap", NULL};
	CHECK(parse(two) == CLI_USAGE, "two files are usage");
	char *unknown[] = {"tessel", "-x", NULL};
	CHECK(parse(unknown) == CLI_USAGE, "an unknown option is usage");
	char *empty[] = {"tessel", "", NULL};
	CHECK(parse(empty) == CLI_USAGE, "an empty file name too");
	char *late[] = {"tessel", "--version", "x", NULL};
	CHECK(parse(late) == CLI_USAGE, "--version takes nothing after it");

	return test_summary();
}

