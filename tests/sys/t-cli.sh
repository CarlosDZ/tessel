#!/bin/sh
tessel=${TESSEL:-./tessel}
run=${TESSEL_RUN:-}
version=$(grep '^version=' metapkg | cut -d= -f2)
fail=0

t() {
	$run "$tessel" "$@"
}

check() {
	if [ "$1" = "$2" ]; then
		echo "ok - $3"
	else
		echo "not ok - $3 (got '$1', want '$2')"
		fail=1
	fi
}

check "$(t --version | tr -d '\r')" "tessel $version" \
	"--version prints the version"
t --help >/dev/null
check $? 0 "--help exits 0"
t -x 2>/dev/null
check $? 2 "an unknown option exits 2"
check "$(t -x 2>&1 >/dev/null | head -1 | tr -d '\r')" "usage: tessel [file]" \
	"the usage goes to stderr"
exit $fail

