#include <stdint.h>
#include <stdlib.h>

#include "anim.c"
#include "ase.c"
#include "doc.c"
#include "import.c"
#include "project.c"
#include "text-langs.c"
#include "text.c"
#include "tile.c"
#include "undo.c"

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size) {
	char err[DOC_ERR];
	struct doc *d, *back;
	void *buf;
	size_t len;
	int why;

	if (ase_import(data, size, "Layer {1}", "anim", &d, &why) < 0)
		return 0;
	if (project_save(d, &buf, &len, err) < 0 ||
	    project_load(buf, len, &back, err) < 0)
		abort();
	doc_free(back);
	free(buf);
	doc_free(d);
	return 0;
}
