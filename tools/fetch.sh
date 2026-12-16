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
*.tar.gz | *.tar.bz2 | *.tar.xz)
	mkdir "$tmp/x"
	tar -xf "$tmp/download" -C "$tmp/x"
	set -- "$tmp"/x/*
	if [ $# -eq 1 ] && [ -d "$1" ]; then
		mv "$1" "$dir"
	else
		mv "$tmp/x" "$dir"
	fi
	rm -rf "$tmp"
	;;
*)
	mv "$tmp/download" "$tmp/${url##*/}"
	mv "$tmp" "$dir"
	;;
esac
