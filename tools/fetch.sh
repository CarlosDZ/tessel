#!/bin/sh
set -eu

if [ $# -ne 3 ]; then
	echo "usage: fetch.sh <url> <sha256> <dir>" >&2
	exit 2
fi
url=$1
sum=$2
dir=$3
tmp=$dir.part

rm -rf "$dir" "$tmp"
mkdir -p "$tmp"
curl -fsSL -o "$tmp/download" "$url"
got=$(sha256sum "$tmp/download" | cut -d' ' -f1)
if [ "$got" != "$sum" ]; then
	echo "fetch.sh: $url: sha256 $got, want $sum" >&2
	rm -rf "$tmp"
	exit 1
fi
case $url in
*.tar.gz)
	tar -xzf "$tmp/download" -C "$tmp" --strip-components=1
	rm "$tmp/download"
	;;
*)
	mv "$tmp/download" "$tmp/${url##*/}"
	;;
esac
mv "$tmp" "$dir"
