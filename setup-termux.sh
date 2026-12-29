#!/data/data/com.termux/files/usr/bin/bash
# Fura3DXPlus built on the phone itself, in Termux: from your game files to the app, with no PC (docs/ANDROID_ON_DEVICE.md).
# Paste this one line into Termux:
#
#     curl -fsSL https://raw.githubusercontent.com/FuraHan/Fura3DXPlus/main/setup-termux.sh | bash
#
# (or, in a copy of the code: bash setup-termux.sh). It takes the newest release. Run it again for an update, another edition or game, more free space, or
# to remove it. Options, after `bash -s --`: --edition full|lite|mini|micro (--lite is short for the second), --main (the code as it is now, for testing),
# and the game's folder if it is not found by itself.
set -e
REPO=${FURA_REPO:-https://github.com/FuraHan/Fura3DXPlus}
DIR="$HOME/Fura3DXPlus"
main=""
args=()
for a in "$@"; do if [ "$a" = --main ]; then main=1; else args+=("$a"); fi; done

case "$PREFIX" in
  */com.termux/*) ;;
  *) echo "This is for Termux on an Android phone or handheld. On a PC run setup.bat (Windows) or ./setup.sh."; exit 1 ;;
esac

echo
echo "== Fura3DXPlus for Android, built on this device =="
echo "Keep the device plugged in. The first time takes about half an hour on a handheld, most of it with nothing to do."
echo

termux-wake-lock 2>/dev/null || true   # (Android leaves the processor running while Termux works)

if [ ! -d "$HOME/storage/shared" ] && ! ls /sdcard/ >/dev/null 2>&1; then
  echo "Termux needs to see your files (the game folder, and where the app is put). Tap ALLOW on the question that comes up."
  termux-setup-storage || true
  for i in 1 2 3 4 5 6 7 8 9 10; do ls /sdcard/ >/dev/null 2>&1 && break; sleep 2; done
fi

# the packages (each on its own: one that fails does not stop the others). No Java, Android SDK or shader compiler: the parts of the app
# that need them come ready-made with the code.
need=""
for p in python python-numpy python-pillow python-cryptography ffmpeg clang git vulkan-headers; do  # (vulkan-headers: the app's Vulkan renderer is compiled here)
  dpkg -s "$p" >/dev/null 2>&1 || need="$need $p"
done
works() { python -c "import numpy, PIL.Image, cryptography.hazmat.primitives.hashes" 2>/dev/null; }
if [ -n "$need" ] || ! works; then
  [ -n "$need" ] && echo "Installing:$need"
  # Termux first brought fully up to date: a package installed into an older Termux can need a newer library than the one there (the
  # signing library's "libssl.so.4 not found"). (--force-confnew: an update never stops to ask about a changed config file)
  echo "Bringing Termux's packages up to date first (a few minutes the first time)"
  pkg update -y -o Dpkg::Options::=--force-confnew || apt update
  for try in 1 2 3; do  # (a download cut off part way leaves a half-updated Termux: tried again)
    pkg upgrade -y -o Dpkg::Options::=--force-confnew && break
    echo "!! the update did not finish (the connection?): trying again"; sleep 5
  done
  works || need="$need openssl python-cryptography python-numpy python-pillow"  # (installed again over a broken one)
  for p in $need; do
    pkg install -y -o Dpkg::Options::=--force-confnew "$p" || echo "!! could not install $p (see above)"
  done
  works || echo "!! Python's numpy, Pillow or cryptography does not load (above). Check the connection, then run this again."
fi
# Termux's Python names its platform "android", and Unicorn then loads libunicorn.so, where the one it compiles here is libunicorn.so.2: linked
unicorn_link() {
  python -c 'import importlib.util as u, os
s = u.find_spec("unicorn")
d = os.path.join(list(s.submodule_search_locations)[0], "lib") if s and s.submodule_search_locations else ""
if d and os.path.isfile(os.path.join(d, "libunicorn.so.2")) and not os.path.exists(os.path.join(d, "libunicorn.so")):
    os.symlink("libunicorn.so.2", os.path.join(d, "libunicorn.so"))' 2>/dev/null || true
}
unicorn_link
if ! python -c "import capstone, unicorn" 2>/dev/null; then
  echo "Installing capstone and unicorn (they are compiled here: about 10 minutes, once)"
  for p in cmake make binutils; do dpkg -s "$p" >/dev/null 2>&1 || pkg install -y "$p" || true; done
  pip install capstone unicorn
  unicorn_link
  python -c "import capstone, unicorn" || echo "!! capstone or unicorn does not load (above). Check the connection, then run this again."
fi

# the code: this copy when run from one, else ~/Fura3DXPlus (downloaded, or brought up to date)
here="$(cd "$(dirname "${BASH_SOURCE[0]:-$0}")" 2>/dev/null && pwd || true)"
if [ -n "$here" ] && [ -f "$here/build.py" ] && [ -f "$here/tools/setup_termux.py" ]; then
  DIR="$here"
else
  # the newest release (v1.7.2, not a test one); nothing when there is no connection
  new=$(git ls-remote --tags --refs "$REPO" 'v*' 2>/dev/null | sed 's#.*refs/tags/##' | grep -E '^v[0-9]+(\.[0-9]+)*$' | sort -V | tail -n 1 || true)
  [ -n "$main" ] && new=main
  if [ -d "$DIR/.git" ]; then
    have=v$(sed -n 's/^version = "\(.*\)"/\1/p' "$DIR/tools/setup_gui/Cargo.toml" 2>/dev/null | head -n 1)
    if [ -z "$new" ]; then
      echo "Could not look for a new version (no connection?): carrying on with $have"
    elif [ "$new" != main ] && [ "$(printf '%s\n%s\n' "$new" "$have" | sort -V | tail -n 1)" = "$have" ]; then
      echo "Fura3DXPlus $have is here, the newest release"   # (or newer than it: never back to an older one)
    else
      echo "Updating Fura3DXPlus: $have to $new"
      { git -C "$DIR" fetch --depth 1 origin "$new" && git -C "$DIR" checkout -q FETCH_HEAD; } || echo "!! could not update the code (carrying on with $have)"
    fi
  elif [ -z "$new" ]; then
    echo "Could not reach $REPO. Check the connection, then run this again."
    exit 1
  elif [ -e "$DIR" ]; then
    echo "$DIR is there already but is not a copy this script made. Move it away, then run this again."
    exit 1
  else
    echo "Downloading Fura3DXPlus $new to $DIR"
    git -c advice.detachedHead=false clone -q --depth 1 --branch "$new" "$REPO" "$DIR"
  fi
  mkdir -p "$DIR/.super3dx" && touch "$DIR/.super3dx/termux-copy"   # (this script's own copy: "remove everything" takes away nothing else)
fi
cd "$DIR"
# (a pipe gave this script its input: the questions below are read from the keyboard)
exec python tools/setup_termux.py ${args[@]+"${args[@]}"} </dev/tty
