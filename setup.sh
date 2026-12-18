#!/bin/sh
# Unified Fura3DXPlus setup & builder (Linux / macOS)
# Choose: Data only (output/data/), Platform build(s) only (output/<platform>/), Both, or Tool install.
# Usage: ./setup.sh [optional args for setup.py]

cd "$(dirname "$0")" || exit 1

if [ ! -f "setup.py" ]; then
  echo "[ERROR] setup.py not found! Make sure you downloaded the full repository."
  exit 1
fi

if [ "$1" = "--cli" ]; then
  shift
elif [ "$#" -eq 0 ] && { [ -n "${DISPLAY:-}" ] || [ -n "${WAYLAND_DISPLAY:-}" ] || [ "$(uname -s)" = "Darwin" ]; }; then
  for gui_bin in "./Fura3DXPlus-Setup" "./output/Fura3DXPlus-Setup" "./tools/setup_gui/target/release/Fura3DXPlus-Setup"; do
    if [ -x "$gui_bin" ]; then
      exec "$gui_bin"
    fi
  done
fi

if [ -x ".super3dx/venv/bin/python" ]; then
  exec .super3dx/venv/bin/python setup.py "$@"
fi

if command -v python3 >/dev/null 2>&1; then
  exec python3 setup.py "$@"
fi

echo "[ERROR] Python 3 is not installed."
echo "  - Ubuntu/Debian : sudo apt install python3 python3-pip python3-venv"
echo "  - Arch/CachyOS  : sudo pacman -S python python-pip"
echo "  - Fedora        : sudo dnf install python3 python3-pip"
echo "  - macOS         : brew install python3"
exit 1
