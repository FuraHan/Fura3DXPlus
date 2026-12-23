#!/usr/bin/env python3
"""What must never be inside something shipped: a save, a log, a test's settings, this computer's folders. Exit status 1 if there is any.
usage: leftovers.py FOLDER|ZIP|APK ...      (build_apk.py and the console packages run it on what they are about to pack)"""
import os
import re
import sys
import zipfile

NAMES = re.compile(r"(?:.*/)?(?:build-info\.json|env\.txt|test\.env|log(?:-prev)?\.txt|look\.txt|perf\.log|audio\.raw|mini\.json|garage\d[^/]*|slot|option|online|bindings|"
                   r"timezone|dlc_state\.cfg|dlc_times\.txt|(?:save|save-run|shots|captures|backups|records|ghosts)/.*)")
HOME = os.path.expanduser("~").encode()
SMALL = 1 << 20  # shortcut: a bigger data file (models, sound) is not read for the home folder, raise it if one ever holds text


def why(name, size, read):
    """what is wrong with one file (its path in the package, size, a function that reads it), or None"""
    if NAMES.fullmatch(name):
        return "a save, log or test file"
    if (size <= SMALL or name.endswith((".so", ".BIN", ".PBP", ".nro"))) and len(HOME) > 5 and HOME in read():
        return "holds the path " + HOME.decode()
    return None


def of_files(pairs):
    """pairs: (path on disk, path in the package)"""
    def read(p):
        with open(p, "rb") as f:
            return f.read()
    return [(n, w) for p, n in pairs for w in [why(n, os.path.getsize(p), lambda: read(p))] if w]


def of(path):
    if os.path.isdir(path):
        return of_files((os.path.join(d, f), os.path.relpath(os.path.join(d, f), path)) for d, _, fs in os.walk(path, followlinks=True) for f in fs)
    with zipfile.ZipFile(path) as z:
        return [(i.filename, w) for i in z.infolist() if not i.is_dir() for w in [why(i.filename, i.file_size, lambda: z.read(i))] if w]


if __name__ == "__main__":
    for bad in ("build-info.json", "data/env.txt", "assets/wmmt/save/garage1", "USRDIR/garage1.bak", "records/a.rec", "log-prev.txt"):
        assert why(bad, 0, bytes), bad
    for good in ("ghosts.bin", "assets/wmmt/menu.bin", "data/records.bin", "lib/arm64-v8a/libwmmt.so", "options.lua"):
        assert not why(good, 0, bytes), good
    found = [(p, n, w) for p in sys.argv[1:] for n, w in of(p)]
    for p, n, w in found:
        print("LEFTOVER in %s: %s (%s)" % (p, n, w))
    sys.exit(1 if found else 0)
