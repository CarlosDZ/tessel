#include <stdlib.h>
#include <string.h>

#include "test.h"
#include "text-langs.c"
#include "text.c"

static struct tconf g;

static int braces(const char *s) {
	int set = 0;

	for (; *s; s++)
		if (s[0] == '{' && s[1] >= '1' && s[1] <= '9' && s[2] == '}')
			set |= 1 << (s[1] - '1');
	return set;
}

static int complete(int lang, int *missing, int *extra, int *holes) {
	static char seen[TEXT_COUNT];
	struct text en;

	*missing = *extra = *holes = 0;
	memset(seen, 0, sizeof(seen));
	if (text_load(&en, 0) < 0 ||
	    tconf_parse(text_langs[lang].data, text_langs[lang].len, &g))
		return 0;
	for (int i = 0; i < g.n; i++) {
		int id = text_key(&g, &g.items[i]);

		if (id < 0 || seen[id]) {
			(*extra)++;
			continue;
		}
		seen[id] = 1;
		if (braces(g.items[i].value) != braces(text_get(&en, id)))
			(*holes)++;
	}
	for (int i = 0; i < TEXT_COUNT; i++)
		*missing += !seen[i];
	text_free(&en);
	return 1;
}

static void test_languages(void) {
	CHECK(text_nlangs >= 2 && !strcmp(text_langs[0].code, "en") &&
	          text_lang("es") > 0 && text_lang("xx") < 0,
	      "English comes first, and Spanish is there");
	for (int i = 0; i < text_nlangs; i++) {
		struct text t;
		int missing = 0, extra = 0, holes = 0, ok;
		char what[96];

		ok = text_load(&t, i) == 0 && complete(i, &missing, &extra, &holes) &&
		     !missing && !extra && !holes && *text_get(&t, TEXT_LANG_NAME);
		snprintf(what, sizeof(what),
		         "%s loads and has each text once, with the same {n}",
		         text_langs[i].code);
		CHECK(ok, what);
		if (!ok)
			printf("# %d missing, %d unknown or twice, %d with other {n}\n",
			       missing, extra, holes);
		text_free(&t);
	}
	CHECK(TEXT_COUNT <= TCONF_ITEMS_MAX - 32,
	      "a language file stays under the limit of libconf");
}

static void test_load(void) {
	struct text t;

	CHECK(text_load(&t, text_lang("es")) == 0 &&
	          !strcmp(text_get(&t, TEXT_ACT_UNDO), "Deshacer") &&
	          !strcmp(text_get(&t, TEXT_MENU_FILE), "Archivo"),
	      "texts are looked up by number");
	CHECK(!strcmp(text_get(&t, -1), "") &&
	          !strcmp(text_get(&t, TEXT_COUNT), ""),
	      "an unknown number gives an empty text");
	text_free(&t);
	CHECK(text_load(&t, text_nlangs) == -2 && text_load(&t, -1) == -2,
	      "an unknown language is refused");
	CHECK(text_id("act.undo") == TEXT_ACT_UNDO && text_id("act") < 0 &&
	          text_id("lang.name") == TEXT_LANG_NAME,
	      "a key gives its number");
}

static void test_fallback(void) {
	static const char en[] = "act {\n\tundo = \"Undo\"\n\tredo = \"Redo\"\n}\n";
	static const char half[] = "act {\n\tundo = \"Annuler\"\n}\n";
	static const char bad[] = "act {\n\tundo = Annuler\n}\n";
	static const char odd[] = "act {\n\tundo = \"A\"\n\tnope = \"B\"\n}\n";
	const struct text_lang langs[] = {{"en", en, sizeof(en) - 1},
	                                  {"fr", half, sizeof(half) - 1},
	                                  {"xx", bad, sizeof(bad) - 1},
	                                  {"yy", odd, sizeof(odd) - 1}};
	struct text t;

	CHECK(text_load_from(&t, langs, 4, 1) == 0 &&
	          !strcmp(text_get(&t, TEXT_ACT_UNDO), "Annuler") &&
	          !strcmp(text_get(&t, TEXT_ACT_REDO), "Redo") &&
	          !strcmp(text_get(&t, TEXT_ACT_COPY), ""),
	      "what a language lacks comes in English");
	text_free(&t);
	CHECK(text_load_from(&t, langs, 4, 2) == -2 && t.err == 2 &&
	          t.err_line == 2,
	      "a text goes in quotes");
	CHECK(text_load_from(&t, langs, 4, 3) == -2 && t.err_line == 3,
	      "an unknown key is an error");
}

static void test_fill(void) {
	const char *args[] = {"walk", "12"};
	char out[64], small[8];

	CHECK(text_fill(out, sizeof(out), "Frame {2} of {1}", args, 2) == 16 &&
	          !strcmp(out, "Frame 12 of walk"),
	      "holes are filled in any order");
	CHECK(text_fill(out, sizeof(out), "{1}{3}{x}{", args, 2) == 8 &&
	          !strcmp(out, "walk{x}{"),
	      "a missing argument leaves nothing, and other braces stay");
	CHECK(text_fill(small, sizeof(small), "ab{1}", args, 1) == 6 &&
	          !strcmp(small, "abwalk"),
	      "it fits");
	CHECK(text_fill(small, sizeof(small), "abcde\xe2\x80\xa6", args, 0) == 8 &&
	          !strcmp(small, "abcde"),
	      "a cut text does not end in half a letter");
	CHECK(text_fill(small, sizeof(small), "abcdef\xc3\xb1", args, 0) == 8 &&
	          !strcmp(small, "abcdef"),
	      "not even right at the end");
}

int main(void) {
	test_languages();
	test_load();
	test_fallback();
	test_fill();
	return test_summary();
}
