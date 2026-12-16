#!/bin/sh
set -u

here=$(cd "$(dirname "$0")" && pwd)
data=${XDG_DATA_HOME:-$HOME/.local/share}
bin=$HOME/.local/bin
icon=$data/icons/hicolor/256x256/apps/tessel.png

fail() {
	echo "tessel: $1" >&2
	exit 1
}

refresh() {
	if command -v update-mime-database >/dev/null 2>&1; then
		update-mime-database "$data/mime" >/dev/null 2>&1
	fi
	if command -v update-desktop-database >/dev/null 2>&1; then
		update-desktop-database "$data/applications" >/dev/null 2>&1
	fi
	if command -v gtk-update-icon-cache >/dev/null 2>&1; then
		gtk-update-icon-cache -q -t "$data/icons/hicolor" >/dev/null 2>&1
	fi
	return 0
}

case "${1-}" in
-u)
	rm -f "$bin/tessel" "$data/applications/tessel.desktop" \
		"$data/mime/packages/tessel.xml" "$icon" ||
		fail "cannot remove the files"
	rm -rf "$data/tessel" || fail "cannot remove $data/tessel"
	refresh
	echo "tessel: removed"
	exit 0
	;;
"") ;;
*)
	echo "usage: install.sh [-u]" >&2
	exit 2
	;;
esac

mkdir -p "$bin" "$data/applications" "$data/mime/packages" \
	"$(dirname "$icon")" "$data/tessel" || fail "cannot make the folders"
cp "$here/tessel" "$bin/tessel.new" && chmod 755 "$bin/tessel.new" &&
	mv -f "$bin/tessel.new" "$bin/tessel" || fail "cannot write $bin/tessel"
sed "s|^Exec=tessel |Exec=\"$bin/tessel\" |" "$here/tessel.desktop" \
	>"$data/applications/tessel.desktop" &&
	cp "$here/tessel.xml" "$data/mime/packages/tessel.xml" &&
	cp "$here/tessel.png" "$icon" &&
	cp -R "$here/LICENSE.txt" "$here/licenses" "$data/tessel/" ||
	fail "cannot write in $data"
refresh
echo "tessel: installed in $bin/tessel"
case ":$PATH:" in
*":$bin:"*) ;;
*) echo "tessel: $bin is not in PATH, but the menu and the files open it" ;;
esac
