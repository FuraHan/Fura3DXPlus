#!/bin/sh
# Shortcut to build Nintendo Switch output via the unified setup.py (reuses shared output/data/).
cd "$(dirname "$0")/.." || exit 1
exec ./setup.sh --mode build --platforms switch "$@"
