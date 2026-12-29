#!/usr/bin/env python3
"""The text of a GitHub release: what to download, then this version's part of CHANGELOG_FURA.md. Exit status 1 if a version was forgotten.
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

DOWNLOADS = """## Which file to download

| Play on | Download | Start | Also needed |
|---|---|---|---|
| Windows | `Fura3DXPlus-Setup-{tag}-windows-x64.zip` | `setup.bat` | Nothing: the setup downloads its tools |
| Linux | `Fura3DXPlus-Setup-{tag}-linux-x64.tar.gz` | `./setup.sh` | `gcc`, the SDL2 development files, `ffmpeg`, Python 3.9 or newer |
| macOS | `Fura3DXPlus-Setup-{tag}-macos-universal.tar.gz` | `./setup.sh` | Xcode command line tools, then `brew install python sdl2 ffmpeg` |
| Nintendo Switch 1 | The Linux file is easiest | Tick **Switch** in the setup | On 64-bit Linux the setup downloads devkitPro. On Windows and macOS you install it yourself ([guide]({blob}/docs/platforms/SWITCH.md)) |
| Android, built on a PC | The file for your PC | Tick **Android** in the setup | Android SDK with its NDK, and JDK 17 ([guide]({blob}/docs/platforms/ANDROID.md)) |
| Android, without a PC | None | The line below, in Termux | About 15 GB free ([steps]({blob}/docs/ANDROID_ON_DEVICE.md)) |

These files hold the setup, not the finished game. Unpack one, start it and point it at your own legal dump of *Wangan Midnight Maximum Tune 3DX+* (Export or Japan). It builds the game on your computer. **No game files are included.**

The line for Termux:

```sh
curl -fsSL https://raw.githubusercontent.com/FuraHan/Fura3DXPlus/main/setup-termux.sh | bash
```

- **Full** has every feature. **Lite** is Super3DX+ with this fork's platform, graphics and network fixes. You choose in the setup ([editions]({blob}/docs/features/EDITIONS.md)).
- You have an earlier version already? The setup can take its converted data, saves and mods, so nothing is converted twice.
- **Source code (zip, tar.gz)** is the same without the Setup app: `setup.bat` and `./setup.sh` open a text menu there.
- The setup is not signed, so Windows or macOS may warn you the first time you open it.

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
    print(DOWNLOADS.format(tag=tag, blob=blob) + "## What is new\n\n" + absolute(news, blob))


if __name__ == "__main__":
    log = "# Log\n\n## v1.7.10 (x)\nten\n\n---\n\n## v1.7.1 (y)\n### A\none [g](docs/a.md)\n\n---\n\n## v1.7.0\nold\n"
    assert section(log, "1.7.1") == "### A\none [g](docs/a.md)" and section(log, "1.7.10") == "ten" and section(log, "1.7.0") == "old"
    assert section(log, "1.7") is None and section(log, "2.0.0") is None
    assert absolute("[g](docs/a.md) [w](https://x.y/z)", "B") == "[g](B/docs/a.md) [w](https://x.y/z)"
    if len(sys.argv) != 2 or not re.fullmatch(r"v\d+\.\d+\.\d+|--version", sys.argv[1]):
        sys.exit(__doc__)
    main(sys.argv[1])
