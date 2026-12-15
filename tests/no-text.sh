#!/bin/sh
set -eu

dir=${1:-src}
found=0
for f in "$dir"/*.c "$dir"/*.h; do
	[ -e "$f" ] || continue
	case ${f##*/} in
	cli.c | main.c) continue ;;
	esac
	out=$(LC_ALL=C awk '
	function flush() {
		if (s ~ /[A-Z]/ || (s ~ /[a-z]/ && s ~ / /) || s ~ /[\200-\377]/)
			printf "%s:%d: \"%s\"\n", FILENAME, start, s
	}
	/^[ \t]*#[ \t]*include/ { next }
	{
		line = $0
		for (i = 1; i <= length(line); i++) {
			c = substr(line, i, 1)
			if (state == "block") {
				if (c == "*" && substr(line, i + 1, 1) == "/") {
					state = ""
					i++
				}
			} else if (state == "str") {
				if (c == "\\") {
					s = s c substr(line, i + 1, 1)
					i++
				} else if (c == "\"") {
					flush()
					state = ""
				} else {
					s = s c
				}
			} else if (state == "chr") {
				if (c == "\\")
					i++
				else if (c == "\x27")
					state = ""
			} else if (c == "/" && substr(line, i + 1, 1) == "/") {
				break
			} else if (c == "/" && substr(line, i + 1, 1) == "*") {
				state = "block"
				i++
			} else if (c == "\"") {
				state = "str"
				s = ""
				start = NR
			} else if (c == "\x27") {
				state = "chr"
			}
		}
	}
	' "$f")
	if [ -n "$out" ]; then
		printf '%s\n' "$out"
		found=1
	fi
done
if [ $found -ne 0 ]; then
	echo "not ok - text in the code: it goes in lang/en"
	exit 1
fi
echo "ok - no text in the code"

