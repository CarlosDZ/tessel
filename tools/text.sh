#!/bin/sh
set -eu

if [ $# -lt 2 ] || { [ "$1" != h ] && [ "$1" != c ]; }; then
	echo "usage: text.sh h|c <reference> [language...]" >&2
	exit 2
fi
what=$1
ref=$2
shift 2

keys() {
	awk '
	/^[ \t]*(#|$)/ { next }
	/^[ \t]*[A-Za-z0-9_.-]+[ \t]*\{/ {
		b = $0
		sub(/^[ \t]*/, "", b)
		sub(/[ \t]*\{.*/, "", b)
		next
	}
	/^[ \t]*\}/ { b = ""; next }
	/=/ {
		k = $0
		sub(/^[ \t]*/, "", k)
		sub(/[ \t]*=.*/, "", k)
		print (b == "" ? k : b "." k)
	}
	' "$1"
}

if [ "$what" = h ]; then
	printf '#ifndef TESSEL_TEXT_IDS_H\n#define TESSEL_TEXT_IDS_H\n\n'
	printf 'enum text_id {\n'
	keys "$ref" | awk '{ id = toupper($0); gsub(/[.-]/, "_", id)
		print "\tTEXT_" id "," }'
	printf '\tTEXT_COUNT\n};\n\nenum action {\n'
	keys "$ref" | awk '/^act\./ { id = toupper(substr($0, 5))
		gsub(/[.-]/, "_", id); print "\tACT_" id "," }'
	printf '\tACT_COUNT\n};\n\n#endif\n'
	exit 0
fi

printf '#include "text.h"\n\nconst char *const text_keys[TEXT_COUNT] = {\n'
keys "$ref" | awk '{ print "\t\"" $0 "\"," }'
printf '};\n\nconst int act_texts[ACT_COUNT] = {\n'
keys "$ref" | awk '/^act\./ { id = toupper($0); gsub(/[.-]/, "_", id)
	print "\tTEXT_" id "," }'
printf '};\n'
n=0
for f in "$ref" "$@"; do
	printf '\nstatic const char lang_%d[] = {\n' "$n"
	od -An -v -tx1 "$f" | sed -e 's/ \([0-9a-f][0-9a-f]\)/0x\1, /g' \
		-e 's/^/\t/' -e 's/[ \t]*$//'
	printf '\t0};\n'
	n=$((n + 1))
done
printf '\nconst struct text_lang text_langs[] = {\n'
n=0
for f in "$ref" "$@"; do
	printf '\t{"%s", lang_%d, sizeof(lang_%d) - 1},\n' "${f##*/}" "$n" "$n"
	n=$((n + 1))
done
printf '};\n\nconst int text_nlangs = %d;\n' "$n"

