#!/bin/sh
[ "${OUT:-frost}" = frost ] || exit 0
tessel=${TESSEL:-./tessel}
export HOME=/nonexistent XDG_CONFIG_HOME=/nonexistent
fail=0

check() {
	if [ "$1" = "$2" ]; then
		echo "ok - $3"
	else
		echo "not ok - $3 (got '$1', want '$2')"
		fail=1
	fi
}

"$tessel" 2>/dev/null
check $? 2 "without a file it exits 2"
check "$("$tessel" 2>&1 >/dev/null)" \
	"tessel: in Tundra the file goes with the command: tessel name.toap" \
	"and says how to give one"
"$tessel" gato.toap </dev/null >/dev/null 2>&1
check $? 1 "out of a terminal it exits 1"
check "$("$tessel" gato.toap 2>&1 </dev/null >/dev/null)" \
	"tessel: the input and the output have to be a terminal" \
	"and says why"
exit $fail

