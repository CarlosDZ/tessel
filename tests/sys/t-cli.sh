#!/bin/sh
tessel=${TESSEL:-./tessel}
version=$(grep '^version=' metapkg | cut -d= -f2)
fail=0

check() {
	if [ "$1" = "$2" ]; then
		echo "ok - $3"
	else
		echo "not ok - $3 (got '$1', want '$2')"
		fail=1
	fi
}

check "$("$tessel" --version)" "tessel $version" "--version prints the version"
"$tessel" --help >/dev/null
check $? 0 "--help exits 0"
"$tessel" -x 2>/dev/null
check $? 2 "an unknown option exits 2"
check "$("$tessel" -x 2>&1 >/dev/null | head -1)" "usage: tessel [file]" \
	"the usage goes to stderr"
exit $fail

