#!/bin/sh
# Fura3DXPlus - Nintendo Switch setup (Linux / macOS)
# Run this AFTER building a desktop port (./setup.sh), or pass an existing Fura3DXPlus-* build folder:
#   ./setup-switch.sh [-y|--yes] [path/to/Fura3DXPlus-Export]

cd "$(dirname "$0")" || exit 1

if [ -x ".super3dx/venv/bin/python" ]; then
    PY=".super3dx/venv/bin/python"
elif command -v python3 >/dev/null 2>&1; then
    PY="python3"
else
    echo "[ERROR] Python 3 is not installed."
    echo "  - Ubuntu/Debian : sudo apt install python3 python3-pip python3-venv"
    echo "  - Arch/CachyOS  : sudo pacman -S python python-pip"
    echo "  - Fedora        : sudo dnf install python3 python3-pip"
    echo "  - macOS         : brew install python3"
    exit 1
fi

exec "$PY" build.py switch-setup "$@"
