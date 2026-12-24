#!/bin/bash
# mkpatch.sh ps3|psp: the edits made in <console>/build/src, as <console>/patches/port.patch
E=$(cd "$(dirname "$0")/.." && pwd); C=$1; mkdir -p "$E/$C/patches"
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; ln -s "$E/../src" "$T/a"; ln -s "$E/$C/build/src" "$T/b"
(cd "$T" && diff -ruN -x phys_rc.c a/ b/ > "$E/$C/patches/port.patch"); [ $? -le 1 ] && grep -c '^@@' "$E/$C/patches/port.patch"
