#!/usr/bin/env python3
"""Unified cross-platform setup & builder for Fura3DXPlus (Linux / Windows / macOS / Nintendo Switch / Android; PS3 / PSP on Linux).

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
    python3 setup.py --mode build --edition mini|micro --platforms android,ps3,psp    (PS3: Mini, Micro; PSP: Micro)
    python3 setup.py --mode tools [--platforms windows,switch,android] [-y]
"""
import argparse
import hashlib
import json
import os
import platform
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
from setupkit import ask, yes, step, run_logged, explain_failure, find_game, game_from, browse_folder  # noqa: E402
import gemballa  # noqa: E402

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


def small_platforms(lite=False):
    """what Mini (lite: Micro) is built for: the PS3 / PSP ports have no other edition, and build on Linux only"""
    return ["android"] + ((["ps3", "psp"] if lite else ["ps3"]) if host_platform() == "linux" else [])


def data_status():
    menu_bin = os.path.join(DATA_DIR, "menu.bin")
    phys_img = os.path.join(DATA_DIR, "phys.img")
    info = B.read_info(DATA_DIR) or {}
    ready = os.path.isfile(menu_bin) and os.path.isfile(phys_img)
    return ready, info


def gui_step(cur, total, msg):
    """Emit structured progress marker for the Fura3DXPlus Setup GUI when FURA_GUI=1."""
    if os.environ.get("FURA_GUI"):
        print("[FURA_STEP %d/%d] %s" % (cur, total, msg), flush=True)


def platform_status(lite=False):
    base = os.path.join(OUTPUT_DIR, "lite") if lite else OUTPUT_DIR
    bin_base = "Fura3DXPlusLite" if lite else "Fura3DXPlus"
    android_dir = os.path.join(base, "android")
    checks = {
        "linux": os.path.isfile(os.path.join(base, "linux", bin_base)),
        "windows": os.path.isfile(os.path.join(base, "windows", bin_base + ".exe")),
        "macos": os.path.isfile(os.path.join(base, "macos", bin_base + ".app", "Contents", "MacOS", bin_base)),
        "switch": os.path.isfile(os.path.join(base, "switch", bin_base, bin_base + ".nro")),
        "android": (
            os.path.isfile(os.path.join(android_dir, bin_base + ".apk"))
            or os.path.isfile(os.path.join(android_dir, bin_base + "-noembed.apk"))
        ),
    }
    return checks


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


def ensure_data_tools(auto_yes=False, need_ffmpeg=True):
    """Ensure Python venv modules + ffmpeg are ready for data conversion."""
    # If system Python is missing converter packages but .super3dx/venv already exists,
    # re-exec directly into it to avoid PEP 668 errors and redundant pip calls.
    if any(not B._has(m) for m in B.REQ_MODULES):
        vpy = _existing_venv_python()
        if vpy:
            sys.exit(subprocess.run([vpy] + sys.argv).returncode)
    B.ensure_modules()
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


def ensure_platform_tools(targets, auto_yes=False):
    """Ensure compilers, SDL2, and Switch devkitPro are installed for all requested target platforms."""
    hp = host_platform()
    ok = True
    for t in targets:
        if t == "windows":
            if not (B.find_zig() or B.which("x86_64-w64-mingw32-gcc-posix", "x86_64-w64-mingw32-gcc")):
                if _confirm("Download portable Zig compiler for Windows target?", True, auto_yes):
                    B.setup_zig()
                else:
                    ok = False
            else:
                say("[windows] C compiler: found")
            if not B.sdl2_mingw():
                if _confirm("Download SDL2 + ANGLE libraries for Windows target?", True, auto_yes):
                    B.setup_sdl2()
                else:
                    ok = False
            else:
                say("[windows] SDL2 + ANGLE: found")
        elif t == "linux":
            if hp != "linux":
                say("[linux] Native Linux builds require a Linux host.")
                ok = False
                continue
            missing = []
            if not B.which("gcc", "clang", "cc"):
                missing.append("gcc/clang")
            has_sdl = bool(B.which("sdl2-config")) or (
                bool(B.which("pkg-config")) and subprocess.run([B.which("pkg-config"), "--exists", "sdl2"]).returncode == 0
            )
            if not has_sdl:
                missing.append("SDL2 dev files")
            if missing:
                say("[linux] Missing: %s" % ", ".join(missing))
                say("  Ubuntu/Debian: sudo apt install build-essential libsdl2-dev libegl1-mesa-dev libgles2-mesa-dev")
                say("  Arch/CachyOS : sudo pacman -S base-devel sdl2 mesa")
                ok = False
            else:
                say("[linux] C compiler + SDL2: found")
        elif t == "macos":
            if hp != "macos":
                say("[macos] macOS builds require a Mac.")
                ok = False
                continue
            missing = []
            if not B.which("clang", "cc"):
                missing.append("Xcode command line tools (xcode-select --install)")
            if not (B.which("sdl2-config") or (B.which("pkg-config") and subprocess.run([B.which("pkg-config"), "--exists", "sdl2"]).returncode == 0)):
                missing.append("SDL2 (brew install sdl2)")
            if missing:
                say("[macos] Missing: %s" % ", ".join(missing))
                ok = False
            else:
                say("[macos] Clang + SDL2: found")
        elif t == "switch":
            local_dkp = os.path.join(ROOT, "platform", "switch", ".devkitpro", "opt", "devkitpro")
            has_dkp = bool(os.environ.get("DEVKITPRO")) or os.path.isdir(os.path.join(local_dkp, "libnx")) or (os.name == "nt" and B.msys2_bash())
            if has_dkp:
                say("[switch] devkitPro / libnx: found")
            elif hp == "linux" and platform.machine() in ("x86_64", "AMD64"):
                if _confirm("Download portable devkitPro + libnx + switch-sdl2 + switch-mesa into platform/switch/.devkitpro/?", True, auto_yes):
                    B.run([sys.executable, os.path.join(ROOT, "platform", "switch", "build_switch.py"), "setup-dkp"], cwd=ROOT)
                else:
                    ok = False
            elif os.name == "nt":
                say("[switch] devkitPro MSYS2 was not found at C:\\devkitPro.")
                say("  Install devkitPro Updater (https://github.com/devkitPro/installer/releases), select 'Nintendo Switch Development',")
                say("  then in devkitPro MSYS2 run: dkp-pacman -S switch-dev switch-sdl2 switch-mesa switch-zlib switch-curl")
                ok = False
            else:
                say("[switch] Set DEVKITPRO and install switch-dev, switch-sdl2, switch-mesa, switch-zlib, switch-curl (see docs/SWITCH.md).")
                ok = False
        elif t == "android":
            sdk = B.find_android_sdk()
            jdk = B.find_jdk()
            if sdk and jdk:
                say("[android] SDK (%s) + JDK (%s): found" % (sdk, jdk))
            else:
                if not sdk:
                    say("[android] Missing Android SDK (build-tools 35+, platform, NDK) — set ANDROID_HOME or install to ~/Android/Sdk.")
                if not jdk:
                    say("[android] Missing JDK (javac + keytool) — set JAVA_HOME or install OpenJDK 17+.")
                ok = False
        elif t in ("ps3", "psp"):
            missing = B.console_missing(t) if hp == "linux" else ["a Linux host"]
            if missing:
                say("[%s] Missing: %s" % (t, ", ".join(missing)))
                say("  How to install them: docs/platforms/PS3_PSP.md, Build.")
                ok = False
            else:
                say("[%s] Toolchain + ISO tool: found" % t)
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


def run_data_pipeline(arcade_arg=None, gem_arg=None, full=False, no_media=False, auto_yes=False):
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
    jp = B.ask_gemballa(info if info and info.get("main_md5") == md5 else None, gem_arg) if region == "Export" else None
    if jp:
        os.environ["SUPER3DX_GEMBALLA"] = jp
    else:
        os.environ.pop("SUPER3DX_GEMBALLA", None)

    redo = B.steps_to_redo(info) if (ready and not full and info and info.get("main_md5") == md5) else None
    gem_change = redo is not None and bool(jp) != bool(B.gemballa_of(info))
    if gem_change:
        redo = [s for s in B.STEP_ONLY if s in redo or s in B.GEM_STEPS]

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
        rc = run_logged(cmd_gen, log)
        if rc:
            explain_failure(log, rc)
            return rc
        for s in redo:
            if s not in B.GEN_STEPS:
                if no_media and s == "sound":
                    continue
                cmd_conv = [sys.executable, os.path.join(ROOT, "tools", "pipeline.py"), "convert", game, "--only", s]
                if no_media:
                    cmd_conv.append("--no-media")
                rc = run_logged(cmd_conv, log)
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
        rc = run_logged(cmd, log)
        if rc:
            explain_failure(log, rc)
            return rc

    B.write_info(DATA_DIR, md5, region, game)
    say("\nData ready in %s (%.1f min)." % (DATA_DIR, (time.time() - t0) / 60.0))
    return 0


def run_platform_builds(targets, opt="-O2", jobs=None, auto_yes=False, icon_arg=None, embed=True, novk=False, lite=False, abi="arm64", mini_args=None):
    """Compile and stage each selected platform into output/[lite/]<platform>/ without duplicating output/data/."""
    if not jobs:
        jobs = os.cpu_count() or 2
    missing_gen = [f for f in B.GENERATED if not os.path.isfile(os.path.join(ROOT, f))]
    if missing_gen:
        say("\n[ERROR] Missing generated C sources (%s)." % ", ".join(missing_gen))
        say("Run Data conversion first (Mode 1 or Mode 3) so generated headers & phys_rc.c exist.")
        return 1

    mini = mini_args is not None  # Mini / Micro: mini_args are tools/mini.py's options
    ed = ("Micro" if lite else "Mini") if mini else "Lite" if lite else "Full"
    allowed = small_platforms(lite) if mini else ["linux", "windows", "macos", "switch", "android"]
    wrong = [t for t in targets if t not in allowed]
    if wrong:
        say("\n[ERROR] %s is not built for %s here (it is for: %s). PS3: Mini or Micro, PSP: Micro, both on Linux." % (ed, ", ".join(wrong), ", ".join(allowed)))
        return 1
    if "psp" in targets and mini_args[mini_args.index("--scenery") + 1] != "none":
        say("\n[ERROR] The PSP has no memory for city buildings: use --scenery none.")
        return 1
    say("\n--- Step: Build Platform Outputs [%s] (%s) ---" % (ed, ", ".join(targets)))
    total_steps = len(targets) + 1
    gui_step(1, total_steps, "Checking tools for %s..." % ", ".join(targets))
    if not ensure_platform_tools(targets, auto_yes=auto_yes):
        return 1

    if mini:
        say("\n>>> Making the smaller data copy (output/mini/data)")
        rc = subprocess.call([sys.executable, os.path.join(ROOT, "tools", "mini.py")] + mini_args)
        if rc:
            return rc

    for idx, t in enumerate(targets, 1):
        gui_step(idx + 1, total_steps, "Building %s (%s)..." % (t, ed))
        say("\n>>> Building target: %s (%s)" % (t, ed))
        t0 = time.time()
        if t == "switch":
            B.switch_build(icon_arg, lite=lite)
        elif t == "android":
            B.android_build(embed=embed, icon_arg=icon_arg, novk=novk, lite=lite, abi=abi, mini=mini)
        elif t in ("ps3", "psp"):
            B.console_build(t, lite=lite, jobs=jobs)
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
        elif t in ("ps3", "psp"):
            say("  %-11s : %s  (holds the game's data: do not share it)" % (t, os.path.join(base_out, t, bin_base + ".iso")))
            if t == "psp":
                say("                for a real PSP: %s.zip, not the ISO" % bin_base)
        else:
            say("  %-11s : %s" % (t, os.path.join(base_out, t)))
    say("============================================================")
    return 0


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
    say("    q) Quit")

    choice = ask("\nChoice [2]: " if ready else "\nChoice [3]: ", "2" if ready else "3").strip().lower()
    if choice == "q":
        return 0
    if choice == "1":
        return run_data_pipeline(args.arcade, args.gemballa, args.full, args.no_media, args.auto_yes)
    if choice == "2":
        if not ready:
            say("\n[NOTE] output/data/ is not present yet. You can still compile binaries if generated C headers exist.")
        plats = prompt_platforms("build")
        if not plats:
            return 0
        icon = args.icon
        if "switch" in plats and not icon:
            say("\nCustom Switch icon (enter image path, 'default' to reset to black FDX, or press Enter to keep current):")
            ans_ic = ask("> ").strip()
            if ans_ic:
                icon = ans_ic
        return run_platform_builds(plats, args.opt, args.jobs, args.auto_yes, icon_arg=icon, embed=not args.no_embed, novk=args.novk, abi=args.abi)
    if choice == "3":
        plats = prompt_platforms("build")
        if not plats:
            return 0
        icon = args.icon
        if "switch" in plats and not icon:
            say("\nCustom Switch icon (enter image path, 'default' to reset to black FDX, or press Enter to keep current):")
            ans_ic = ask("> ").strip()
            if ans_ic:
                icon = ans_ic
        rc = run_data_pipeline(args.arcade, args.gemballa, args.full, args.no_media, args.auto_yes)
        if rc != 0:
            return rc
        return run_platform_builds(plats, args.opt, args.jobs, args.auto_yes, icon_arg=icon, embed=not args.no_embed, novk=args.novk, abi=args.abi)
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
    say("Unknown choice: %s" % choice)
    return 1


def parse_platforms_arg(raw, avail=None):
    avail = avail or available_platforms()
    valid = ("linux", "windows", "macos", "switch", "android", "ps3", "psp")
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
    ap.add_argument("arcade", nargs="?", help="Optional path to WMMT 3DX+ arcade dump folder (with main and data/)")
    ap.add_argument("--mode", choices=["data", "build", "both", "tools"], help="Non-interactive action mode")
    ap.add_argument("--edition", choices=["full", "lite", "mini", "micro"], default="full", help="Edition to build: full (all features), lite (100%% vanilla Super3DX+ + platform/net fixes), mini / micro (Android, PS3, PSP: full / lite with smaller data)")
    ap.add_argument("--scenery", choices=["none", "half", "full"], default="none", help="Mini / Micro: city scenery, none = no buildings (tools/mini.py)")
    ap.add_argument("--cars", choices=["half", "full"], default="half", help="Mini / Micro: car and wheel textures")
    ap.add_argument("--roads", choices=["half", "full"], default="half", help="Mini / Micro: road, wall and 32-bit city textures at half size")
    ap.add_argument("--movies", action=argparse.BooleanOptionalAction, default=False, help="Mini / Micro: keep the attract and tutorial videos")
    ap.add_argument("--night", action=argparse.BooleanOptionalAction, default=False, help="Mini / Micro: keep the night city maps")
    ap.add_argument("--ghosts", type=int, default=20, help="Mini / Micro: Ghost Battle starters kept per area (0: all)")
    ap.add_argument("--bgm-kbps", type=int, default=64, help="Mini / Micro: music bitrate (0: as it is)")
    ap.add_argument("--lite", action="store_true", help="Alias for --edition lite")
    ap.add_argument("--platforms", default="host", help="Comma-separated targets: host, linux, windows, macos, switch, android, all; mini / micro: android, ps3, psp (micro only), all")
    ap.add_argument("--embed", action="store_true", help="Android: embed output/data/ inside standalone APK (default)")
    ap.add_argument("--no-embed", action="store_true", help="Android: lightweight APK without embedded data (push via adb)")
    ap.add_argument("--novk", action="store_true", help="Android: OpenGL ES (3, or 2 on older GPUs) instead of Vulkan")
    ap.add_argument("--abi", choices=["arm64", "armv7", "all"], default="arm64", help="Android: arm64 (default), armv7 (32-bit phones / Android TV boxes, separate -armv7 APK) or all")
    ap.add_argument("--gemballa", metavar="JAPAN_DUMP", help="Path to Japan dump for Gemballa cars, or 'none'")
    ap.add_argument("--full", action="store_true", help="Force full data reconversion")
    ap.add_argument("--no-media", action="store_true", help="Skip audio/movie conversion during data build")
    ap.add_argument("-O", dest="opt", default="-O2", help="Compiler optimization flag (default: -O2)")
    ap.add_argument("-j", "--jobs", type=int, default=os.cpu_count() or 2, help="Parallel compile jobs")
    ap.add_argument("-y", "--yes", dest="auto_yes", action="store_true", help="Auto-confirm tool download prompts")
    ap.add_argument("--icon", metavar="IMAGE_PATH", help="Optional custom Switch icon image (PNG/JPG/WEBP -> 256x256 baseline JPEG), or 'default'")
    args = ap.parse_args()
    is_lite = bool(args.lite or args.edition in ("lite", "micro"))
    mini_args = None
    if args.edition in ("mini", "micro"):
        mini_args = ["--scenery", args.scenery, "--cars", args.cars, "--roads", args.roads, "--bgm-kbps", str(args.bgm_kbps), "--ghosts", str(args.ghosts),
                     "--movies" if args.movies else "--no-movies", "--night" if args.night else "--no-night"]
        if args.platforms == "host":
            args.platforms = "android"
    avail = small_platforms(is_lite) if mini_args else None

    try:
        if not args.mode:
            if args.icon:
                B.install_switch_icon(args.icon)
                sys.exit(0)
            sys.exit(interactive_main(args))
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
            rc = run_data_pipeline(args.arcade, args.gemballa, args.full, args.no_media, args.auto_yes)
            if rc == 0:
                gui_step(2, 2, "Game data ready!")
            sys.exit(rc)
        if args.mode == "build":
            plats = parse_platforms_arg(args.platforms, avail)
            sys.exit(run_platform_builds(plats, args.opt, args.jobs, args.auto_yes, icon_arg=args.icon, embed=not args.no_embed, novk=args.novk, lite=is_lite, abi=args.abi, mini_args=mini_args))
        if args.mode == "both":
            plats = parse_platforms_arg(args.platforms, avail)
            gui_step(1, len(plats) + 2, "Converting shared game data (output/data/)...")
            rc = run_data_pipeline(args.arcade, args.gemballa, args.full, args.no_media, args.auto_yes)
            if rc != 0:
                sys.exit(rc)
            sys.exit(run_platform_builds(plats, args.opt, args.jobs, args.auto_yes, icon_arg=args.icon, embed=not args.no_embed, novk=args.novk, lite=is_lite, abi=args.abi, mini_args=mini_args))
    except KeyboardInterrupt:
        sys.exit("\nStopped. Nothing is broken: run setup again whenever you like.")


if __name__ == "__main__":
    main()
