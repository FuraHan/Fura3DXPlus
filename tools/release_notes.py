#!/usr/bin/env python3
"""The text of a GitHub release: how to get it, then this version's part of CHANGELOG_FURA.md. Exit status 1 if a version was forgotten.
usage: release_notes.py vX.Y.Z      (.github/workflows/release.yml runs it; steps: docs/dev/RELEASE.md)
       release_notes.py --version   (prints the version of these sources, with the v)"""
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
REPO = "https://github.com/FuraHan/Fura3DXPlus"

VERSIONS = {  # every place that holds the version (docs/dev/RELEASE.md), and how it looks there
    "src/menu.h": r'PORT_VERSION "([\d.]+)"',
    "platform/switch/Makefile": r"APP_VERSION\s*:=\s*([\d.]+)",
    "platform/switch/build_switch.py": r'APP_VERSION = "([\d.]+)"',
    "platform/android/build_apk.py": r'VERSION_CODE, VERSION_NAME = "\d+", "([\d.]+)-fura"',
    "platform/android/prebuilt/stamp.json": r'"version": "([\d.]+)-fura"',
    "build.py": r"<key>CFBundle(?:Short)?Version(?:String)?</key><string>([\d.]+)</string>",
    "tools/setup_gui/Cargo.toml": r'(?m)^version = "([\d.]+)"',
    "Cargo.lock": r'name = "fura3dxplus-setup"\nversion = "([\d.]+)"',
    "README.md": r"badge/Release-v([\d.]+)-",
    "docs/fura/ROADMAP.md": r"\*\*Current release:\*\* `v([\d.]+)`",
}

DOWNLOADS = """## How to get it

Download **Source code** below and unpack it. It has the setup, with a window for Windows, Linux and macOS, and it builds the game on your computer from your own legal dump of *Wangan Midnight Maximum Tune 3DX+* (Export or Japan). **There is no finished game and there are no game files in it.**

| Your computer | Start | Also needed |
|---|---|---|
| Windows | `setup-gui.exe` | Python 3.9 or newer. Without it, start `setup.bat` once: it installs Python |
| Linux (64-bit PC) | `./setup-gui-linux` | Python 3.9 or newer, `gcc`, the SDL2 development files, `ffmpeg` |
| macOS | `./setup-gui-macos` | Xcode command line tools, then `brew install python sdl2 ffmpeg` |
| Android, without a PC | The line below, in Termux | About 15 GB free ([steps]({blob}/docs/ANDROID_ON_DEVICE.md)) |

The Switch and Android versions are built on one of these computers: switch them on in the window ([Switch]({blob}/docs/platforms/SWITCH.md), [Android]({blob}/docs/platforms/ANDROID.md)). `setup.bat` and `./setup.sh` do the same jobs in a text menu.

The line for Termux:

```sh
curl -fsSL https://raw.githubusercontent.com/FuraHan/Fura3DXPlus/main/setup-termux.sh | bash
```

- **Full** has every feature. **Lite** is Super3DX+ with this fork's platform, graphics and network fixes. You choose in the setup ([editions]({blob}/docs/features/EDITIONS.md)).
- You have an earlier version already? The setup can take its converted data, saves and mods, so nothing is converted twice.
- The window is not signed, so Windows or macOS may warn you the first time or refuse to open it. The text menu works without it.

"""


def section(changelog, version):
    """this version's part of the change log, without its heading, or None"""
    m = re.search(r"(?ms)^## v%s(?![\d.])[^\n]*\n(.*?)(?=^## v|\Z)" % re.escape(version), changelog)
    return re.sub(r"\n---\s*\Z", "", m.group(1).rstrip()).strip() if m else None


def absolute(text, blob):
    """links to files of the repository, made to work on the release's page"""
    return re.sub(r"\]\((?!https?://|#)([^)]+)\)", r"](%s/\1)" % blob, text)


def read(rel):
    with open(os.path.join(ROOT, rel), encoding="utf-8") as f:
        return f.read()


def main(arg):
    version = re.search(VERSIONS["src/menu.h"], read("src/menu.h")).group(1)
    if arg == "--version":
        return print("v" + version)
    tag, want = arg, arg[1:]
    wrong = ["%s says %s" % (f, " and ".join(sorted(set(found))) or "nothing") for f, rx in VERSIONS.items()
             for found in [re.findall(rx, read(f))] if set(found) != {want}]
    if wrong:
        sys.exit("not a release of %s:\n  %s" % (tag, "\n  ".join(wrong)))
    news = section(read("CHANGELOG_FURA.md"), want)
    if not news:
        sys.exit("CHANGELOG_FURA.md has no text for " + tag)
    blob = "%s/blob/%s" % (REPO, tag)
    print(DOWNLOADS.format(blob=blob) + "## What is new\n\n" + absolute(news, blob))


if __name__ == "__main__":
    log = "# Log\n\n## v1.7.10 (x)\nten\n\n---\n\n## v1.7.1 (y)\n### A\none [g](docs/a.md)\n\n---\n\n## v1.7.0\nold\n"
    assert section(log, "1.7.1") == "### A\none [g](docs/a.md)" and section(log, "1.7.10") == "ten" and section(log, "1.7.0") == "old"
    assert section(log, "1.7") is None and section(log, "2.0.0") is None
    assert absolute("[g](docs/a.md) [w](https://x.y/z)", "B") == "[g](B/docs/a.md) [w](https://x.y/z)"
    if len(sys.argv) != 2 or not re.fullmatch(r"v\d+\.\d+\.\d+|--version", sys.argv[1]):
        sys.exit(__doc__)
    main(sys.argv[1])
