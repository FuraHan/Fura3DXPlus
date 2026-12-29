#!/usr/bin/env python3
"""Whether the ready-made Setup apps in the main folder (setup-gui...) were built from these sources. Exit status 1 if one is missing or older. Steps: docs/dev/RELEASE.md
usage: check_app.py [--stamp]   (--stamp: print what belongs in tools/setup_gui/stamp.txt; .github/workflows/release.yml does it where the apps are built)"""
import hashlib
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
GUI = os.path.join(ROOT, "tools", "setup_gui")
APPS = ("setup-gui.exe", "setup-gui-linux", "setup-gui-macos")


def stamp():
    files = [os.path.join(ROOT, "Cargo.toml"), os.path.join(ROOT, "Cargo.lock"), os.path.join(GUI, "Cargo.toml")]
    files += sorted(os.path.join(d, f) for s in ("src", "fonts") for d, _, fs in os.walk(os.path.join(GUI, s)) for f in fs)
    h = hashlib.sha256()
    for p in files:
        with open(p, "rb") as f:
            data = f.read().replace(b"\r\n", b"\n")
        if p.endswith(("Cargo.toml", "Cargo.lock")):  # (the app reads its version when it starts: a bump alone needs no new programs)
            data = re.sub(rb'(name = "fura3dxplus-setup"\nversion = )"[^"]*"', rb"\1", data)
        h.update(os.path.relpath(p, ROOT).replace(os.sep, "/").encode() + b"\0" + data + b"\0")
    return h.hexdigest()


if __name__ == "__main__":
    if sys.argv[1:] == ["--stamp"]:
        print(stamp())
        sys.exit()
    bad = [a for a in APPS if not os.path.isfile(os.path.join(ROOT, a)) or os.name != "nt" and not os.access(os.path.join(ROOT, a), os.X_OK)]
    if bad:
        sys.exit("missing or not executable: " + ", ".join(bad))
    with open(os.path.join(GUI, "stamp.txt")) as f:
        if f.read().strip() != stamp():
            sys.exit("setup-gui.exe, setup-gui-linux and setup-gui-macos are older than their sources: build them again (docs/dev/RELEASE.md)")
    print("the ready-made Setup apps are current")
