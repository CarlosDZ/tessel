#ifdef _WIN32
	.section .rdata,"dr"
#else
	.section .rodata
#endif

#define EMBED(name, path)                                                      \
	.balign 16;                                                                \
	.globl name;                                                               \
name:                                                                          \
	.incbin path;                                                              \
	.globl name##_end;                                                         \
name##_end:

EMBED(embed_mono, EMBED_MONO)
EMBED(embed_bold, EMBED_BOLD)
EMBED(embed_symbols, EMBED_SYMBOLS)
EMBED(embed_theme, EMBED_THEME)
EMBED(embed_terminus, EMBED_TERMINUS)

#ifndef _WIN32
	.section .note.GNU-stack, "", @progbits
#endif

