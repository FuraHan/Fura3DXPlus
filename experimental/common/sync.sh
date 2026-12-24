#!/bin/bash
# sync.sh ps3|psp: a fresh copy of src/ in <console>/build/src with <console>/patches/*.patch applied.
# Files whose content is unchanged keep their time, so make only rebuilds what changed.
set -e
E=$(cd "$(dirname "$0")/.." && pwd); C=$1; [ -d "$E/$C" ] || { echo "sync.sh ps3|psp"; exit 1; }
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
rsync -a --exclude phys/phys_rc.c "$E/../src/" "$T/src/"
for p in "$E/$C"/patches/*.patch; do [ -e "$p" ] || continue; (cd "$T/src" && patch -p1 --no-backup-if-mismatch -F0 -s < "$p") || { echo "CONFLICT in $p"; exit 1; }; done
mkdir -p "$E/$C/build/src"; rsync -rc --delete --exclude phys/phys_rc.c "$T/src/" "$E/$C/build/src/"
