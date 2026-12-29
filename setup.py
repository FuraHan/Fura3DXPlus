#!/usr/bin/env python3
"""Unified cross-platform setup & builder for Fura3DXPlus (Linux / Windows / macOS / Nintendo Switch / Android).

Produces ONE shared converted game data folder (`output/data/`) and per-platform binaries
(`output/linux/`, `output/windows/`, `output/macos/`, `output/switch/Fura3DXPlus/`, `output/android/`)
WITHOUT duplicating `data/` inside desktop/Switch platform folders.

Interactive usage:
    ./setup.sh              (Linux / macOS)
    setup.bat               (Windows)
    python3 setup.py        (any OS)

Direct CLI usage:
    python3 setup.py --mode data [ARCADE_DUMP] [--gemballa JP_DUMP|none] [--full] [--no-media]
    python3 setup.py --mode build --platforms linux,switch,android [--embed|--no-embed] [-O -O2] [-j 8] [-y]
    python3 setup.py --mode both [ARCADE_DUMP] --platforms linux,switch,android [--gemballa JP_DUMP|none]
    python3 setup.py --mode build --edition mini|micro --platforms android
    python3 setup.py --mode tools [--platforms windows,switch,android] [-y]
    python3 setup.py --mode adopt FOLDER_OR_ZIP     (an earlier build's converted data, so that nothing is converted twice)
    python3 setup.py --mode data --keep-data        (update such data without converting all of it again)
    python3 setup.py --mode status [ARCADE_DUMP]    (what is here and what is missing, as JSON: for the Setup app)
    python3 setup.py --mode update [--check]        (the newest release into this folder; --check: only what it is, as JSON)
"""
import argparse
import hashlib
import json
import os
import platform
import re
import shutil
import subprocess
import sys
import time

ROOT = os.path.dirname(os.path.abspath(__file__))
OUTPUT_DIR = os.path.join(ROOT, "output")
DATA_DIR = os.path.join(OUTPUT_DIR, "data")
SAVE_DIR = os.path.join(OUTPUT_DIR, "save")
sys.path.insert(0, ROOT)
sys.path.insert(0, os.path.join(ROOT, "tools"))

import build as B  # noqa: E402
from setupkit import ask, yes, step, run_logged, explain_failure, find_game, game_from, browse_folder, identify, find_other, DATA_WEIGHTS  # noqa: E402
import gemballa  # noqa: E402
import setup_adopt  # noqa: E402
import updater  # noqa: E402

BUILD_PY_SUBCMDS = {
    "wizard", "update", "pi", "android", "switch", "switch-setup",
    "gensrc", "refresh", "doctor", "setup-zig", "setup-sdl2",
    "data", "exe", "package", "all",
}


def host_platform():
    if os.name == "nt":
        return "windows"
    if platform.system() == "Darwin":
        return "macos"
    return "linux"


def say(*args):
    print(*args, flush=True)


def available_platforms():
    hp = host_platform()
    if hp == "linux":
        return ["linux", "windows", "switch", "android"]
    if hp == "windows":
        return ["windows", "switch", "android"]
    return ["macos", "switch", "android"]


def data_status():
    setup_adopt.recover(DATA_DIR)
    menu_bin = os.path.join(DATA_DIR, "menu.bin")
    phys_img = os.path.join(DATA_DIR, "phys.img")
    info = B.read_info(DATA_DIR) or {}
    ready = os.path.isfile(menu_bin) and os.path.isfile(phys_img)
    return ready, info


def gui_step(cur, total, msg):
    """Emit structured progress marker for the Fura3DXPlus Setup GUI when FURA_GUI=1."""
    if os.environ.get("FURA_GUI"):
        print("[FURA_STEP %d/%d] %s" % (cur, total, msg), flush=True)


def built_files(edition="full"):
    """{platform: the program each platform's build of this edition makes}; more than one name for Android (with and without the data inside)"""
    lite = edition in ("lite", "micro")
    base = os.path.join(OUTPUT_DIR, "lite") if lite else OUTPUT_DIR
    if edition in ("mini", "micro"):
        apk = "Fura3DXPlus-" + edition.capitalize()
        files = {}
    else:
        apk = nm = "Fura3DXPlusLite" if lite else "Fura3DXPlus"
        files = {
            "linux": [os.path.join(base, "linux", nm)],
            "windows": [os.path.join(base, "windows", nm + ".exe")],
            "macos": [os.path.join(base, "macos", nm + ".app", "Contents", "MacOS", nm)],
            "switch": [os.path.join(base, "switch", nm, nm + ".nro")],
        }
    files["android"] = [os.path.join(base, "android", apk + abi + end) for abi in ("", "-armv7") for end in (".apk", "-noembed.apk")]
    return files


def platform_status(lite=False):
    return {p: any(os.path.isfile(f) for f in files) for p, files in built_files("lite" if lite else "full").items()}


def _confirm(question, default=True, auto_yes=False):
    if auto_yes:
        say("%s [%s] y (--yes)" % (question, "Y/n" if default else "y/N"))
        return True
    return yes(question, default=default)


def _existing_venv_python():
    """Return the existing .super3dx/venv Python executable if present and we are not already inside it."""
    if sys.prefix != getattr(sys, "base_prefix", sys.prefix):
        return None
    venv = os.path.join(ROOT, ".super3dx", "venv")
    for d in ("Scripts", "bin"):
        for n in ("python.exe", "python3.exe", "python", "python3"):
            cand = os.path.join(venv, d, n)
            if os.path.isfile(cand):
                return cand
    return None


def demangler():
    """whether tools/sysdeps.py demangle_many() can work here"""
    return bool(B.which("c++filt", "llvm-cxxfilt", "g++", "clang++", "x86_64-w64-mingw32-g++") or B.find_zig())


def ensure_data_tools(auto_yes=False, need_ffmpeg=True):
    """Ensure Python venv modules + ffmpeg are ready for data conversion."""
    # If system Python is missing converter packages but .super3dx/venv already exists,
    # re-exec directly into it to avoid PEP 668 errors and redundant pip calls.
    if any(not B._has(m) for m in B.REQ_MODULES):
        vpy = _existing_venv_python()
        if vpy:
            sys.exit(subprocess.run([vpy] + sys.argv).returncode)
    B.ensure_modules()
    if not demangler():  # (a fresh Windows has none)
        say("\nThe tool that reads the names in the game's program was not found. The portable Zig compiler has one.")
        if not _confirm("Download Zig into .super3dx/? (~80 MB)", True, auto_yes):
            return False
        B.setup_zig()
    if not need_ffmpeg:
        return True
    ff = B.find_ffmpeg()
    if not ff and os.name == "nt":
        say("\nffmpeg (converts arcade sound and movies) was not found.")
        if B.which("winget") and _confirm("Install ffmpeg now with winget?", True, auto_yes):
            subprocess.run(["winget", "install", "--id", "Gyan.FFmpeg", "-e", "--accept-package-agreements", "--accept-source-agreements"])
            ff = B.find_ffmpeg()
        if not ff and _confirm("Download a portable copy of ffmpeg into .super3dx/? (~200 MB)", True, auto_yes):
            ff = B.setup_ffmpeg()
    if not ff:
        say("\n[MISSING] ffmpeg is required for audio/movie conversion.")
        if os.name == "nt":
            say("  Install with: winget install Gyan.FFmpeg")
        elif platform.system() == "Darwin":
            say("  Install with: brew install ffmpeg")
        else:
            say("  Install with: sudo apt install ffmpeg   (or pacman -S ffmpeg)")
        return False
    os.environ["FFMPEG"] = ff
    say("ffmpeg: " + ff)
    return True


def _sdl2_dev():
    pkg = B.which("pkg-config")
    return bool(B.which("sdl2-config")) or bool(pkg and subprocess.run([pkg, "--exists", "sdl2"]).returncode == 0)


def tool_status(target):
    """what building for `target` needs ("data": what converting the game needs): a list of {name, state, note, cmd, get}. state: "found", "fetch" (get()
    downloads it into this folder) or "missing" (the player installs it: note says how, cmd is a command to paste)"""
    hp = host_platform()
    rows = []

    def row(name, found, note="", cmd="", get=None, size=""):
        rows.append({"name": name, "state": "found" if found else "fetch" if get else "missing", "cmd": "" if found or get else cmd,
                     "note": "" if found else ("The setup downloads it (%s)." % size if get else note), "get": get})

    def script(*args):
        return lambda: B.run([sys.executable] + list(args), cwd=ROOT)

    if target == "data":
        import importlib.util
        row("Python packages", all(importlib.util.find_spec(m) for m in B.REQ_MODULES), get=B.ensure_modules, size="about 60 MB")
        row("Name reader (Zig)", demangler(), get=B.setup_zig, size="about 80 MB")
        row("ffmpeg", B.find_ffmpeg(), "It converts the sound and the movies.", {"macos": "brew install ffmpeg"}.get(hp, "sudo apt install ffmpeg"),
            B.setup_ffmpeg if hp == "windows" else None, "about 200 MB")
    elif target == "windows":
        row("C compiler (Zig)", B.find_zig() or B.which("x86_64-w64-mingw32-gcc-posix", "x86_64-w64-mingw32-gcc"), get=B.setup_zig, size="about 80 MB")
        row("SDL2 and ANGLE", B.sdl2_mingw(), get=B.setup_sdl2, size="about 20 MB")
    elif target in ("linux", "macos") and hp != target:
        row("A Mac" if target == "macos" else "A Linux computer", False, "This program can only be built on one.")
    elif target == "linux":
        both = "sudo pacman -S base-devel sdl2 mesa" if B.which("pacman") else "sudo dnf install gcc SDL2-devel mesa-libEGL-devel mesa-libGLES-devel" if B.which("dnf") \
            else "sudo apt install build-essential libsdl2-dev libegl1-mesa-dev libgles2-mesa-dev"
        row("C compiler", B.which("gcc", "clang", "cc"), "Install it with your package manager.", both)
        row("SDL2 (development files)", _sdl2_dev(), "Install it with your package manager.", both)
    elif target == "macos":
        row("Xcode command line tools", B.which("clang", "cc"), "Install them from the Terminal.", "xcode-select --install")
        row("SDL2", _sdl2_dev(), "Install it with Homebrew.", "brew install sdl2")
    elif target == "switch":
        local_dkp = os.path.join(ROOT, "platform", "switch", ".devkitpro", "opt", "devkitpro")
        have = bool(os.environ.get("DEVKITPRO")) or os.path.isdir(os.path.join(local_dkp, "libnx")) or (hp == "windows" and bool(B.msys2_bash()))
        fetch = script(os.path.join(ROOT, "platform", "switch", "build_switch.py"), "setup-dkp") if hp == "linux" and platform.machine() in ("x86_64", "AMD64") else None
        if hp == "windows":
            row("devkitPro", have, "Install devkitPro (github.com/devkitPro/installer/releases) with \"Nintendo Switch Development\", then run this in its MSYS2 window.",
                "dkp-pacman -S switch-dev switch-sdl2 switch-mesa switch-zlib switch-curl")
        else:
            row("devkitPro", have, "Install devkitPro (devkitpro.org), then these packages.",
                "sudo dkp-pacman -S switch-dev switch-sdl2 switch-mesa switch-zlib switch-curl", fetch, "about 500 MB unpacked")
    elif target == "android":
        row("Android SDK", B.find_android_sdk(), "Install Android Studio (developer.android.com/studio); in its SDK Manager add Build-Tools 35 or newer and the NDK.")
        row("Java (JDK 17 or newer)", B.find_jdk(), "Install a JDK, or set JAVA_HOME to the one in Android Studio (its folder `jbr`).",
            {"windows": "winget install Microsoft.OpenJDK.17", "macos": "brew install openjdk@17"}.get(hp, "sudo pacman -S jdk17-openjdk" if B.which("pacman") else "sudo apt install openjdk-17-jdk"))
    return rows


def ensure_platform_tools(targets, auto_yes=False):
    """Ensure compilers, SDL2, and Switch devkitPro are installed for all requested target platforms."""
    ok = True
    for t in targets:
        for r in tool_status(t):
            if r["state"] == "found":
                say("[%s] %s: found" % (t, r["name"]))
            elif r["get"] and _confirm("[%s] %s is missing. %s Go on?" % (t, r["name"], r["note"]), True, auto_yes):
                r["get"]()
            else:
                say("[%s] %s: MISSING. %s" % (t, r["name"], r["note"]))
                if r["cmd"]:
                    say("    " + r["cmd"])
                ok = False
    return ok


def prompt_arcade_dump(given_folder=None, auto_yes=False):
    game = game_from(given_folder) if given_folder else None
    if not game and not given_folder:
        for g in B.last_game()[:1]:
            say("Last arcade dump used here:\n    " + g)
            if _confirm("Use it again?", True, auto_yes):
                game = find_game(g)
    while not game:
        if given_folder:
            say("\nNo `main` file and `data/` folder found in: %s" % given_folder)
        say("\nEnter the path to your WMMT 3DX+ arcade dump (Enter to browse, q to quit):")
        ans = ask("> ")
        if ans.lower() == "q":
            return None
        given_folder = ans or browse_folder()
        if not given_folder:
            continue
        game = game_from(given_folder)
    return game


def data_work(ready, info, md5, jp, full=False, keep=False):
    """what the data step has to do for this copy of the game: (kind, quick steps). kind: "full" (convert everything), "old" (the same, unless `keep`: the
    data is good but was made by other tools), "quick" (only these steps) or "none" (only the sources, which are made anew every time)"""
    if full or not ready or not info or info.get("main_md5") != md5:
        return "full", None
    redo = B.steps_to_redo(info)
    if redo is None and not keep:
        return "old", None
    if redo is None:  # (what its own list says is out of date; without a list only Fura3DXPlus' own pictures, which other data never has)
        had = info.get("steps")
        redo = [s for s in B.STEP_ONLY if had.get(s) != B.step_hash(s)] if isinstance(had, dict) else ["extras"]
    if bool(jp) != isinstance(info.get("gemballa"), dict):
        redo = [s for s in B.STEP_ONLY if s in redo or s in B.GEM_STEPS]
    return ("quick" if redo else "none"), redo


def run_data_pipeline(arcade_arg=None, gem_arg=None, full=False, no_media=False, auto_yes=False, keep=False):
    """Convert or incrementally update the single shared output/data/ folder + generated C sources."""
    say("\n--- Step: Game Data & Generated Sources (output/data/) ---")
    if not ensure_data_tools(auto_yes=auto_yes, need_ffmpeg=not no_media):
        return 1

    game = prompt_arcade_dump(arcade_arg, auto_yes=auto_yes)
    if not game:
        return 1

    md5 = hashlib.md5(open(os.path.join(game, "main"), "rb").read()).hexdigest()
    region = B.KNOWN.get(md5, "Custom")
    say("Game dump: %s (%s)" % (game, region))

    ready, info = data_status()
    jp = None
    if region in ("Export", "Japan"):  # (may end with another copy of the game: a damaged one is refused there, and after the Japan one the Export one is offered)
        if region == "Japan" and auto_yes:
            gem_arg = gem_arg or "none"
        picked = B.choose_game(game, gem_arg, [d for d in [B.gemballa_of(info)] if d])
        if not picked:
            return 1
        game, md5, region, jp = picked
    if jp:
        os.environ["SUPER3DX_GEMBALLA"] = jp
    else:
        os.environ.pop("SUPER3DX_GEMBALLA", None)

    kind, redo = data_work(ready, info, md5, jp, full, keep)
    if kind == "old" and not auto_yes:
        say("\nThe data here was made by another version. It can be used as it is, which takes a minute; a few new pictures may be missing.")
        keep = yes("Use it? (n: convert the whole game again)")
        kind, redo = data_work(ready, info, md5, jp, full, keep)
    kept = keep and redo is not None and B.steps_to_redo(info) is None

    t0 = time.time()
    os.makedirs(DATA_DIR, exist_ok=True)
    os.makedirs(SAVE_DIR, exist_ok=True)
    log = os.path.join(ROOT, "build", "logs", "setup-data-%s.txt" % time.strftime("%Y%m%d-%H%M%S"))
    say("(Log: %s)\n" % os.path.relpath(log, ROOT))

    if redo is not None:
        if not redo:
            say("output/data/ is already up to date — regenerating C sources & phys.img only.")
        else:
            say("Incremental data update — redoing quick steps: %s" % ", ".join(redo))
        # Always run gensrc (--phys) so src/*db.h, src/phys/phys_rc.c and output/data/phys.img stay synchronized
        cmd_gen = [sys.executable, os.path.join(ROOT, "tools", "pipeline.py"), "gen", game, "--phys"]
        todo = [s for s in redo if s not in B.GEN_STEPS and not (no_media and s == "sound")]
        parts = ["gen"] + todo
        cost = [DATA_WEIGHTS.get(p, 40) for p in parts]  # (40 s: a map's step, the longest of the steps without a time of their own)
        spans = {p: (sum(cost[:i]) / sum(cost), sum(cost[:i + 1]) / sum(cost)) for i, p in enumerate(parts)}
        rc = run_logged(cmd_gen, log, {"gen": cost[0]}, "reading the game's program", spans["gen"])
        if rc:
            explain_failure(log, rc)
            return rc
        for s in redo:
            if s in todo:
                cmd_conv = [sys.executable, os.path.join(ROOT, "tools", "pipeline.py"), "convert", game, "--only", s]
                if no_media:
                    cmd_conv.append("--no-media")
                rc = run_logged(cmd_conv, log, {s: DATA_WEIGHTS.get(s, 40)}, "updating: " + s, spans[s])
                if rc:
                    explain_failure(log, rc)
                    return rc
        if region == "Export" and not jp:
            B.drop_gemballa(DATA_DIR)
    else:
        say("Running full arcade data conversion into %s (this takes a while on first run)..." % DATA_DIR)
        cmd = [sys.executable, os.path.join(ROOT, "build.py"), "data", game]
        if no_media:
            cmd.append("--no-media")
        rc = run_logged(cmd, log, {k: v for k, v in DATA_WEIGHTS.items() if k != "compile"}, "converting the game")
        if rc:
            explain_failure(log, rc)
            return rc

    B.write_info(DATA_DIR, md5, region, game)
    if kept:  # (still made by other tools: the next data step must know that, and which steps are new)
        new = B.read_info(DATA_DIR)
        new.update(tools=info.get("tools"), core=info.get("core"), built=info.get("built"), kept=True,
                   steps=dict(info.get("steps") or {}, **{s: new["steps"][s] for s in redo}))
        with open(os.path.join(DATA_DIR, "build-info.json"), "w", encoding="utf-8") as f:
            json.dump(new, f, indent=1)
    say("\nData ready in %s (%.1f min)." % (DATA_DIR, (time.time() - t0) / 60.0))
    return 0


def run_platform_builds(targets, opt="-O2", jobs=None, auto_yes=False, icon_arg=None, embed=True, novk=False, lite=False, abi="arm64", mini_args=None, before=0):
    """Compile and stage each selected platform into output/[lite/]<platform>/ without duplicating output/data/.
    before: the steps already done in this run (for the Setup app's count)."""
    if not jobs:
        jobs = os.cpu_count() or 2
    missing_gen = [f for f in B.GENERATED if not os.path.isfile(os.path.join(ROOT, f))]
    if missing_gen:
        say("\n[ERROR] Missing generated C sources (%s)." % ", ".join(missing_gen))
        say("Run Data conversion first (Mode 1 or Mode 3) so generated headers & phys_rc.c exist.")
        return 1
    if (B.read_info(DATA_DIR) or {}).get("adopted"):  # (its physics and pictures may not fit the sources that are here)
        say("\n[ERROR] The data came from an earlier build and has not been matched to this version yet.")
        say("Run the data step once with your copy of the game:  python3 setup.py --mode both --keep-data FOLDER --platforms ...")
        return 1

    mini = mini_args is not None  # Mini / Micro: mini_args are tools/mini.py's options
    ed = ("Micro" if lite else "Mini") if mini else "Lite" if lite else "Full"
    allowed = ["android"] if mini else ["linux", "windows", "macos", "switch", "android"]
    wrong = [t for t in targets if t not in allowed]
    if wrong:
        say("\n[ERROR] %s is not built for %s here (it is for: %s)." % (ed, ", ".join(wrong), ", ".join(allowed)))
        return 1
    say("\n--- Step: Build Platform Outputs [%s] (%s) ---" % (ed, ", ".join(targets)))
    total_steps = before + len(targets) + 1
    gui_step(before + 1, total_steps, "Checking tools for %s..." % ", ".join(targets))
    if not ensure_platform_tools(targets, auto_yes=auto_yes):
        return 1

    if mini:
        say("\n>>> Making the smaller data copy (output/mini/data)")
        rc = subprocess.call([sys.executable, os.path.join(ROOT, "tools", "mini.py")] + mini_args)
        if rc:
            return rc

    for idx, t in enumerate(targets, 1):
        gui_step(before + idx + 1, total_steps, "Building %s (%s)..." % (t, ed))
        say("\n>>> Building target: %s (%s)" % (t, ed))
        t0 = time.time()
        if t == "switch":
            B.switch_build(icon_arg, lite=lite)
        elif t == "android":
            B.android_build(embed=embed, icon_arg=icon_arg, novk=novk, lite=lite, abi=abi, mini=mini)
        else:
            B.build_exe(t, None, opt, jobs, lite=lite)
            B.package(t, lite=lite)
        say("<<< %s (%s) finished in %.1f s" % (t, ed, time.time() - t0))

    base_out = os.path.join(OUTPUT_DIR, "lite") if lite else OUTPUT_DIR
    bin_base = ("Fura3DXPlus-Micro" if lite else "Fura3DXPlus-Mini") if mini else "Fura3DXPlusLite" if lite else "Fura3DXPlus"
    say("\n============================================================")
    say("All requested %s platform builds are ready under: %s" % (ed, base_out))
    say("  Data        : %s" % (os.path.join(OUTPUT_DIR, "mini", "data") if mini else DATA_DIR))
    say("  Shared save : %s" % SAVE_DIR)
    for t in targets:
        if t == "switch":
            say("  switch      : %s" % os.path.join(base_out, "switch", bin_base, bin_base + ".nro"))
        elif t == "android":
            for ab in (("arm64", "armv7") if abi == "all" else (abi,)):
                nm = bin_base + ("" if ab == "arm64" else "-" + ab)
                say("  android     : %s" % os.path.join(base_out, "android", (nm + ".apk") if embed else (nm + "-noembed.apk")))
        else:
            say("  %-11s : %s" % (t, os.path.join(base_out, t)))
    say("============================================================")
    return 0


def earlier_builds():
    """folders beside this one that hold a finished build of the game: its version before this one, say"""
    up = os.path.dirname(ROOT)
    try:
        near = sorted((e.path for e in os.scandir(up) if e.is_dir() and e.name.lower().startswith(("fura3dxplus", "super3dxplus"))), reverse=True)
    except OSError:
        near = []
    return [d for d in near if os.path.realpath(d) != os.path.realpath(ROOT) and setup_adopt.data_in(d)]


def look_at(path):
    """a chosen game folder for the Setup app: {path, version, problem} and the md5 of its main"""
    d, md5 = {"path": path, "version": "", "problem": ""}, None
    if path:
        game = find_game(path)
        if game:
            d["path"] = game
            md5, d["version"], _, problem = identify(game)
            d["problem"] = "This copy will not work: " + problem if problem else ""
            d["version"] = d["version"] or "Custom"
        elif os.path.isfile(path):
            d["problem"] = "This is a file. Unpack it first, then choose the folder with `main` and `data` in it."
        elif os.path.isdir(path):
            d["problem"] = "No file `main` and folder `data` in here. Choose the folder that holds both."
        else:
            d["problem"] = "This folder is not there any more."
    return d, md5


def two_dumps(first, second):
    """the two folders chosen in the Setup app, in either order -> (the game, its md5, the Japan copy for its Gemballa cars). With the Japan version alone
    the second one is where an Export version is still asked for (build.choose_game asks the same in the terminal)"""
    d, md5 = look_at(first or second)
    second = second if first else ""
    j = {"path": second, "problem": ""}
    if second and d["version"] == "Japan" and not d["problem"]:
        e, e_md5 = look_at(second)
        if os.path.realpath(e["path"]) == os.path.realpath(d["path"]):
            j["path"] = ""
        elif e["version"] == "Export" and not e["problem"]:
            d, md5, j["path"] = e, e_md5, d["path"]
        else:
            j["problem"] = e["problem"] or ("This is the Japan version too. Choose the Export version here." if e["version"] == "Japan" else
                                            "This is not the Export version this project knows.")
    if j["path"] and d["version"] != "Japan":
        why = gemballa.problem(j["path"])
        j["problem"] = why[0].upper() + why[1:] + "." if why else ""
    return d, md5, j


def status(dump=None, japan=None, earlier=None):
    """everything the Setup app shows, as one JSON line. The folders given count, else the ones the last build here was made from ("none": no Japan copy)"""
    ready, info = data_status()
    out = {"host": host_platform(), "platforms": available_platforms(), "root": ROOT}

    d, md5, j = two_dumps(dump or next(iter(B.last_game()), "") or info.get("game_dir") or "", "" if japan == "none" else japan or B.gemballa_of(info) or "")
    out["dump"], out["japan"] = d, j
    other = {"Export": "Japan", "Japan": "Export"}.get(d["version"]) if md5 and not d["problem"] and not j["path"] else None
    out["other"] = {"version": other or "", "path": (other and find_other(d["path"], other)) or ""}

    kind, kind_kept = (data_work(ready, info, md5 or info.get("main_md5"), "" if d["version"] == "Japan" else j["path"], keep=k)[0] for k in (False, True))
    out["data"] = {"ready": ready, "region": info.get("region") or "", "gemballa": isinstance(info.get("gemballa"), dict), "built": info.get("built") or "",
                   "adopted": bool(info.get("adopted")), "work": kind, "work_kept": kind_kept, "kept": bool(info.get("kept")),
                   "sources": all(os.path.isfile(os.path.join(ROOT, f)) for f in B.GENERATED) and not info.get("adopted")}
    near = [] if ready or earlier else earlier_builds()[:1]
    out["earlier"] = {"path": earlier or (near[0] if near else ""), "problem": "", "found": bool(near)}
    if out["earlier"]["path"]:
        try:
            out["earlier"].update(setup_adopt.Source(out["earlier"]["path"]).about(OUTPUT_DIR))
        except (setup_adopt.Refused, OSError) as e:
            out["earlier"]["problem"] = str(e)
    out["builds"] = {ed: {p: time.strftime("%Y-%m-%d %H:%M", time.localtime(max(os.path.getmtime(f) for f in fs if os.path.isfile(f))))
                          for p, fs in built_files(ed).items() if any(os.path.isfile(f) for f in fs)} for ed in ("full", "lite", "mini", "micro")}
    out["tools"] = {t: [{k: v for k, v in r.items() if k != "get"} for r in tool_status(t)] for t in ["data"] + available_platforms()}
    # (written for a terminal: no `marks` and no lines broken by hand in the app)
    print(re.sub(r"(?:\\n)? +", " ", json.dumps(out)).replace("`", ""), flush=True)


def prompt_platforms(purpose="build"):
    avail = available_platforms()
    hp = host_platform()
    if purpose == "tools":
        say("\nSelect platform(s) to check/install tools for:")
    else:
        say("\nSelect platform(s) to build (no duplicate data/ will be copied into them):")
    idx = 1
    mapping = {}
    for p in avail:
        tag = " (this OS)" if p == hp else ""
        label = {
            "linux": "Linux%s" % tag + (" -> output/linux/" if purpose == "build" else ""),
            "windows": "Windows%s" % tag + (" (cross-compile via Zig/MinGW)" if hp != "windows" else "") + (" -> output/windows/" if purpose == "build" else ""),
            "macos": "macOS%s" % tag + (" -> output/macos/" if purpose == "build" else ""),
            "switch": "Nintendo Switch" + (" -> output/switch/Fura3DXPlus/Fura3DXPlus.nro" if purpose == "build" else ""),
            "android": "Android APK" + (" -> output/android/Fura3DXPlus.apk (arm64-v8a Vulkan)" if purpose == "build" else " (SDK + NDK + JDK)"),
        }[p]
        say("  %d) %s" % (idx, label))
        mapping[str(idx)] = [p]
        idx += 1
    say("  %d) ALL available (%s)" % (idx, ", ".join(avail)))
    mapping[str(idx)] = list(avail)
    say("  q) Cancel")
    say("  (Tip: enter multiple numbers separated by commas, e.g. 1,3)")

    ans = ask("Choice [1]: ", "1").strip()
    if ans.lower() == "q":
        return None
    chosen = []
    for part in ans.split(","):
        k = part.strip().lower()
        if k in mapping:
            for p in mapping[k]:
                if p not in chosen:
                    chosen.append(p)
        elif k in avail and k not in chosen:
            chosen.append(k)
    return chosen or [hp]


def newer_release(check=False):
    """the newest release on GitHub into this folder (check: only say which it is, as one JSON line for the Setup app)"""
    rel = updater.newest(ROOT, B._get_json)
    git = updater.is_git(ROOT, B.which)
    if check:
        print(json.dumps({"version": rel["version"], "page": rel["page"], "git": git} if rel else {}), flush=True)
        return 0
    if git:
        say("This folder is a git checkout: update it with `git pull`.")
        return 1
    if not rel:
        say("No newer release was found (this is v%s)." % updater.here(ROOT))
        return 1
    gui_step(1, 1, "Updating to v%s..." % rel["version"])
    said = []
    ok = updater.install(ROOT, rel, lambda s: (said.append(s), say(s)), B._soft_download)
    if not ok and os.environ.get("FURA_GUI"):
        print("[FURA_FAIL] " + json.dumps({"step": "", "text": said[-1].strip(), "log": ""}), flush=True)
    return 0 if ok else 1


def offer_release():
    """the text menu's update question; True: a newer setup is in place and has to be started"""
    rel = updater.newest(ROOT, B._get_json)
    if not rel:
        return False
    say("\nFura3DXPlus v%s is out (this is v%s). What is new: %s" % (rel["version"], updater.here(ROOT), rel["page"]))
    if updater.is_git(ROOT, B.which):
        say("This folder is a git checkout: update it with `git pull`.")
        return False
    return yes("Update now? Your game, data and saves stay as they are.") and updater.install(ROOT, rel, say, B._soft_download)


def take_earlier(path):
    """an earlier build's data, saves and mods into output/ (tools/setup_adopt.py)"""
    gui_step(1, 1, "Copying the earlier build's data...")
    try:
        got = setup_adopt.adopt(path, DATA_DIR)
    except (setup_adopt.Refused, OSError) as e:
        if os.environ.get("FURA_GUI"):
            print("[FURA_FAIL] " + json.dumps({"step": "", "text": str(e), "log": ""}), flush=True)
        say("\nNothing was changed. " + str(e))
        return 1
    if got["comes"]:
        say("Its %s came along too." % " and ".join(got["comes"]))
    say("One step is left: the data step with your copy of the game (choice 3 of the menu, or --mode both --keep-data). It takes a minute, not a whole conversion.")
    return 0


def edition_args(args):
    """(whether it is Lite's code, tools/mini.py's options or None) for the chosen edition"""
    mini = None
    if args.edition in ("mini", "micro"):
        mini = ["--scenery", args.scenery, "--cars", args.cars, "--roads", args.roads, "--bgm-kbps", str(args.bgm_kbps), "--ghosts", str(args.ghosts),
                "--movies" if args.movies else "--no-movies", "--night" if args.night else "--no-night"]
    return bool(args.lite or args.edition in ("lite", "micro")), mini


def prompt_edition(now):
    say("\nWhich edition?")
    names = ["full", "lite", "mini", "micro"]
    for i, t in enumerate(("Full: every feature", "Lite: Super3DX+ with this fork's platform, graphics and network fixes", "Mini: Full with smaller data, Android only (experimental)",
                           "Micro: Lite with smaller data, Android only (experimental)"), 1):
        say("  %d) %s" % (i, t))
    a = ask("Choice [%d]: " % (names.index(now) + 1), "").strip().lower()
    return names[int(a) - 1] if a in ("1", "2", "3", "4") else a if a in names else now


def menu_builds(args):
    """the questions before a build -> run_platform_builds' arguments, or None to stop"""
    args.edition = prompt_edition("lite" if args.lite else args.edition)
    args.lite = False
    lite, mini = edition_args(args)
    plats = ["android"] if mini else prompt_platforms("build")
    if not plats:
        return None
    icon = args.icon
    if "switch" in plats and not icon:
        say("\nCustom Switch icon (enter image path, 'default' to reset to black FDX, or press Enter to keep current):")
        icon = ask("> ").strip() or None
    return dict(targets=plats, opt=args.opt, jobs=args.jobs, auto_yes=args.auto_yes, icon_arg=icon, embed=not args.no_embed, novk=args.novk, lite=lite, abi=args.abi, mini_args=mini)


def interactive_main(args):
    ready, info = data_status()
    pstat = platform_status()
    say("")
    say("============================================================")
    say("  Fura3DXPlus Unified Setup (Linux / Windows / macOS / Switch / Android)")
    say("============================================================")
    if ready:
        gem = " + Gemballa" if B.gemballa_of(info) else ""
        say("  Shared data : output/data/  [READY — %s%s, built %s]" % (
            info.get("region", "converted"), gem, info.get("built", "unknown")))
    else:
        say("  Shared data : output/data/  [NOT BUILT YET]")
    built_list = [k for k, v in pstat.items() if v]
    say("  Built plats : %s" % (", ".join(built_list) if built_list else "(none yet)"))
    custom_icon = os.path.join(OUTPUT_DIR, "switch", "custom_icon.jpg")
    say("  Switch icon : %s" % ("CUSTOM (output/switch/custom_icon.jpg)" if os.path.isfile(custom_icon) else "DEFAULT (black FDX on white)"))
    say("")
    say("  What would you like to do?")
    say("    1) Convert / update game data ONLY   (output/data/ + generated C sources)")
    say("    2) Build platform output(s) ONLY     (reuses output/data/, fast!)")
    say("    3) Do BOTH                           (data + selected platform output(s))")
    say("    4) Check / install required tools    (Python venv, Zig, SDL2, ffmpeg, devkitPro, Android SDK)")
    say("    5) Set / reset custom Switch icon    (optional PNG/JPG, or 'default' for FDX)")
    say("    6) Take over an earlier build        (its converted data, saves and mods: nothing is converted twice)")
    say("    q) Quit")

    choice = ask("\nChoice [2]: " if ready else "\nChoice [3]: ", "2" if ready else "3").strip().lower()
    if choice == "q":
        return 0
    if choice == "1":
        return run_data_pipeline(args.arcade, args.gemballa, args.full, args.no_media, args.auto_yes, args.keep_data)
    if choice == "2":
        if not ready:
            say("\n[NOTE] output/data/ is not present yet. You can still compile binaries if generated C headers exist.")
        build = menu_builds(args)
        if not build:
            return 0
        return run_platform_builds(**build)
    if choice == "3":
        build = menu_builds(args)
        if not build:
            return 0
        rc = run_data_pipeline(args.arcade, args.gemballa, args.full, args.no_media, args.auto_yes, args.keep_data)
        if rc != 0:
            return rc
        return run_platform_builds(**build)
    if choice == "4":
        plats = prompt_platforms("tools")
        if not plats:
            return 0
        ensure_data_tools(auto_yes=args.auto_yes)
        ensure_platform_tools(plats, auto_yes=args.auto_yes)
        B.doctor()
        return 0
    if choice == "5":
        say("\nEnter path to a custom Switch icon (PNG/JPG/WEBP, auto-converted to 256x256 baseline RGB JPEG),")
        say("or type 'default' to revert to the black FDX on white default (q to cancel):")
        ans_ic = ask("> ").strip()
        if ans_ic and ans_ic.lower() != "q":
            B.install_switch_icon(ans_ic)
        return 0
    if choice == "6":
        say("\nThe folder of an earlier Fura3DXPlus or Super3DX+, or the data zip made for Android (q to cancel):")
        near = earlier_builds()[:1]
        if near:
            say("  (press Enter for the one beside this folder: %s)" % near[0])
        path = ask("> ", near[0] if near else "q")
        return 0 if path.lower() == "q" else take_earlier(path)
    say("Unknown choice: %s" % choice)
    return 1


def parse_platforms_arg(raw, avail=None):
    avail = avail or available_platforms()
    valid = ("linux", "windows", "macos", "switch", "android")
    if not raw or raw.lower() == "host":
        return [host_platform()]
    if raw.lower() == "all":
        return avail
    out = []
    unknown = []
    for p in raw.split(","):
        p = p.strip().lower()
        if not p:
            continue
        if p == "host":
            p = host_platform()
        if p in valid:
            if p not in out:
                out.append(p)
        else:
            unknown.append(p)
    if unknown:
        sys.exit("[ERROR] Unknown platform(s): %s (valid: host, all, %s)" % (", ".join(unknown), ", ".join(valid)))
    return out or [host_platform()]


def main():
    os.environ["PYTHONUTF8"] = "1"
    for stream in (sys.stdout, sys.stderr):
        try:
            stream.reconfigure(errors="replace")
        except Exception:
            pass

    # If .super3dx/venv already exists and we are running under system Python,
    # re-exec into it up front so interactive menus never restart mid-flow.
    vpy = _existing_venv_python()
    if vpy:
        sys.exit(subprocess.run([vpy] + sys.argv).returncode)

    # Backward compatibility: forward bare build.py subcommands (e.g. `./setup.sh doctor`, `./setup.sh exe --target linux`)
    if len(sys.argv) > 1 and sys.argv[1] in BUILD_PY_SUBCMDS:
        sys.exit(subprocess.call([sys.executable, os.path.join(ROOT, "build.py")] + sys.argv[1:]))

    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("arcade", nargs="?", help="Optional path to WMMT 3DX+ arcade dump folder (with main and data/); with --mode adopt the earlier build")
    ap.add_argument("--mode", choices=["data", "build", "both", "tools", "adopt", "status", "update"], help="Non-interactive action mode")
    ap.add_argument("--edition", choices=["full", "lite", "mini", "micro"], default="full", help="Edition to build: full (all features), lite (100%% vanilla Super3DX+ + platform/net fixes), mini / micro (Android: full / lite with smaller data)")
    ap.add_argument("--scenery", choices=["none", "half", "full"], default="none", help="Mini / Micro: city scenery, none = no buildings (tools/mini.py)")
    ap.add_argument("--cars", choices=["half", "full"], default="half", help="Mini / Micro: car and wheel textures")
    ap.add_argument("--roads", choices=["half", "full"], default="half", help="Mini / Micro: road, wall and 32-bit city textures at half size")
    ap.add_argument("--movies", action=argparse.BooleanOptionalAction, default=False, help="Mini / Micro: keep the attract and tutorial videos")
    ap.add_argument("--night", action=argparse.BooleanOptionalAction, default=False, help="Mini / Micro: keep the night city maps")
    ap.add_argument("--ghosts", type=int, default=20, help="Mini / Micro: Ghost Battle starters kept per area (0: all)")
    ap.add_argument("--bgm-kbps", type=int, default=64, help="Mini / Micro: music bitrate (0: as it is)")
    ap.add_argument("--lite", action="store_true", help="Alias for --edition lite")
    ap.add_argument("--platforms", default="host", help="Comma-separated targets: host, linux, windows, macos, switch, android, all; mini / micro: android")
    ap.add_argument("--embed", action="store_true", help="Android: embed output/data/ inside standalone APK (default)")
    ap.add_argument("--no-embed", action="store_true", help="Android: lightweight APK without embedded data (push via adb)")
    ap.add_argument("--novk", action="store_true", help="Android: OpenGL ES (3, or 2 on older GPUs) instead of Vulkan")
    ap.add_argument("--abi", choices=["arm64", "armv7", "all"], default="arm64", help="Android: arm64 (default), armv7 (32-bit phones / Android TV boxes, separate -armv7 APK) or all")
    ap.add_argument("--gemballa", metavar="JAPAN_DUMP", help="Path to Japan dump for Gemballa cars, or 'none'")
    ap.add_argument("--full", action="store_true", help="Force full data reconversion")
    ap.add_argument("--keep-data", action="store_true", help="Data made by another version (an earlier build's): update only what is quick, do not convert everything again")
    ap.add_argument("--check", action="store_true", help="With --mode update: only look, as JSON")
    ap.add_argument("--earlier", metavar="FOLDER_OR_ZIP", help="With --mode status: an earlier build to look at")
    ap.add_argument("--no-media", action="store_true", help="Skip audio/movie conversion during data build")
    ap.add_argument("-O", dest="opt", default="-O2", help="Compiler optimization flag (default: -O2)")
    ap.add_argument("-j", "--jobs", type=int, default=os.cpu_count() or 2, help="Parallel compile jobs")
    ap.add_argument("-y", "--yes", dest="auto_yes", action="store_true", help="Auto-confirm tool download prompts")
    ap.add_argument("--icon", metavar="IMAGE_PATH", help="Optional custom Switch icon image (PNG/JPG/WEBP -> 256x256 baseline JPEG), or 'default'")
    args = ap.parse_args()
    is_lite, mini_args = edition_args(args)
    if mini_args and args.platforms == "host":
        args.platforms = "android"
    avail = ["android"] if mini_args else None

    try:
        if not args.mode:
            if args.icon:
                B.install_switch_icon(args.icon)
                sys.exit(0)
            if not data_status()[0]:
                B.ensure_modules()  # (starts this script again when it installs something: before the questions, not after)
            if offer_release():
                sys.exit(subprocess.call([sys.executable, os.path.abspath(__file__)] + sys.argv[1:], env=dict(os.environ, SUPER3DX_NO_UPDATE="1")))
            sys.exit(interactive_main(args))
        if args.mode == "update":
            sys.exit(newer_release(args.check))
        if args.mode == "status":
            sys.exit(status(args.arcade, args.gemballa, args.earlier))
        if args.mode == "adopt":
            if not args.arcade:
                sys.exit("--mode adopt needs the folder or the data zip of an earlier build")
            sys.exit(take_earlier(args.arcade))
        if args.mode == "tools":
            plats = parse_platforms_arg(args.platforms, avail)
            gui_step(1, 3, "Checking Python & media tools...")
            ensure_data_tools(auto_yes=args.auto_yes)
            gui_step(2, 3, "Checking platform compilers & SDKs...")
            ok = ensure_platform_tools(plats, auto_yes=args.auto_yes)
            gui_step(3, 3, "Running doctor check...")
            B.doctor()
            sys.exit(0 if ok else 1)
        if args.mode == "data":
            gui_step(1, 2, "Converting shared game data (output/data/)...")
            rc = run_data_pipeline(args.arcade, args.gemballa, args.full, args.no_media, args.auto_yes, args.keep_data)
            if rc == 0:
                gui_step(2, 2, "Game data ready!")
            sys.exit(rc)
        if args.mode == "build":
            plats = parse_platforms_arg(args.platforms, avail)
            sys.exit(run_platform_builds(plats, args.opt, args.jobs, args.auto_yes, icon_arg=args.icon, embed=not args.no_embed, novk=args.novk, lite=is_lite, abi=args.abi, mini_args=mini_args))
        if args.mode == "both":
            plats = parse_platforms_arg(args.platforms, avail)
            gui_step(1, len(plats) + 2, "Converting shared game data (output/data/)...")
            rc = run_data_pipeline(args.arcade, args.gemballa, args.full, args.no_media, args.auto_yes, args.keep_data)
            if rc != 0:
                sys.exit(rc)
            sys.exit(run_platform_builds(plats, args.opt, args.jobs, args.auto_yes, icon_arg=args.icon, embed=not args.no_embed, novk=args.novk, lite=is_lite, abi=args.abi, mini_args=mini_args, before=1))
    except KeyboardInterrupt:
        sys.exit("\nStopped. Nothing is broken: run setup again whenever you like.")


if __name__ == "__main__":
    main()
