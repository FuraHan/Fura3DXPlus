"""The Nintendo Switch setup (`python build.py switch-setup [build_folder]`, or scripts\\setup-switch.bat / ./scripts/setup-switch.sh):
run it AFTER building a desktop port (Windows, Linux, or macOS) with setup.bat / ./setup.sh.

It reuses the already-converted `data/` folder from an existing desktop build
(e.g. Super3DXPlus-Export/ or Super3DXPlus-Japan/, either inside this repo or
passed from another folder), checks for and offers to install missing build
tools (local Python venv, Zig, and devkitPro / Switch portlibs), ensures the
generated C sources + synchronized phys.img exist for this version, compiles
platform/switch/Fura3DXPlus.nro, and stages output-switch/switch/Fura3DXPlus/
ready to copy to the Switch SD card."""
import argparse
import json
import os
import platform
import shutil
import subprocess
import sys
import time

from setupkit import ROOT, say, ask, yes, step, which, game_from, browse_folder, run_logged, explain_failure

# Generated C sources required to compile the Switch NRO (created by `build.py gensrc` / `./setup.sh`).
REQUIRED_GEN = [
    "src/phys/phys_rc.c",
    "src/phys/rc_addr.h",
    "src/cardb.h",
    "src/halodb.h",
    "src/spriteids.h",
    "src/storynight.h",
    "src/stagefxdb.h",
    "src/traildb.h",
]
REQ_MODULES = ("capstone", "unicorn", "PIL", "numpy")
SWITCH_DKP_PKGS = ["switch-dev", "switch-sdl2", "switch-mesa", "switch-zlib", "switch-curl"]
LOCAL_DKP = os.path.join(ROOT, "platform", "switch", ".devkitpro", "opt", "devkitpro")


def _confirm(question, auto_yes=False):
    if auto_yes:
        say("%s [Y/n] y (--yes)" % question)
        return True
    return yes(question, default=True)


def _read_build_info(folder):
    p = os.path.join(folder, "build-info.json")
    if os.path.isfile(p):
        try:
            with open(p, encoding="utf-8") as f:
                return json.load(f)
        except (OSError, ValueError):
            pass
    return {}


def _inspect_build_path(path):
    """Resolve a user-provided path to (build_folder, data_dir, info) or None.
    Accepts:
      - A finished port folder (e.g. Fura3DXPlus-Export/ containing data/menu.bin)
      - A Fura3DXPlus repo folder containing Fura3DXPlus-Export/ or Fura3DXPlus-Japan/
      - A macOS .app bundle (Fura3DXPlus.app/Contents/Resources/data/menu.bin)
      - A converted data/ folder directly (containing menu.bin)
    """
    if not path:
        return None
    p = os.path.abspath(os.path.expanduser(path.strip().strip('"').strip("'")))
    if not os.path.isdir(p):
        return None

    # 1. Direct finished build folder with build-info.json (e.g. Super3DXPlus-Export/)
    if os.path.isfile(os.path.join(p, "build-info.json")) and os.path.isfile(os.path.join(p, "data", "menu.bin")):
        return p, os.path.join(p, "data"), _read_build_info(p)

    # 2. A Super3DXPlus repo directory containing finished Super3DXPlus-* builds
    found = _scan_builds_in(p)
    if len(found) == 1:
        return found[0]
    if len(found) > 1:
        return _prompt_pick_build(found)

    # 3. Direct folder with data/menu.bin (even without build-info.json)
    if os.path.isfile(os.path.join(p, "data", "menu.bin")):
        return p, os.path.join(p, "data"), _read_build_info(p)

    # 4. macOS .app bundle
    mac_res = os.path.join(p, "Contents", "Resources")
    if os.path.isfile(os.path.join(mac_res, "data", "menu.bin")):
        return p, os.path.join(mac_res, "data"), _read_build_info(os.path.dirname(p))

    # 5. Direct converted data/ folder
    if os.path.isfile(os.path.join(p, "menu.bin")):
        parent = os.path.dirname(p)
        return parent, p, _read_build_info(parent)

    return None


def _scan_builds_in(directory):
    """Return list of (folder, data_dir, info) for Fura3DXPlus-* / Super3DXPlus-* finished builds in directory."""
    builds = []
    if not os.path.isdir(directory):
        return builds
    for name in sorted(os.listdir(directory)):
        if not (name.startswith("Fura3DXPlus-") or name.startswith("Super3DXPlus-")):
            continue
        d = os.path.join(directory, name)
        data_dir = os.path.join(d, "data")
        if os.path.isdir(d) and os.path.isfile(os.path.join(data_dir, "menu.bin")):
            builds.append((d, data_dir, _read_build_info(d)))
    return builds


def _prompt_pick_build(builds):
    say("\nMore than one existing build was found:")
    for i, (d, _, inf) in enumerate(builds, 1):
        say("  %d) %s  (%s version, built %s)" % (i, d, inf.get("region", "?"), inf.get("built", "?")))
    pick = ask("Which one should be used for Nintendo Switch? [1] ", "1")
    idx = int(pick) - 1 if pick.isdigit() and 1 <= int(pick) <= len(builds) else 0
    return builds[idx]


def choose_existing_build(hint_path=None):
    """Find an already-built port (Linux/Windows/macOS) in ROOT or from hint_path / prompt."""
    if hint_path:
        res = _inspect_build_path(hint_path)
        if res:
            return res
        say("\nCould not find a converted Fura3DXPlus build (with data/menu.bin) at:\n    %s" % hint_path)

    builds = _scan_builds_in(ROOT)
    if not builds and os.path.isfile(os.path.join(ROOT, "data", "menu.bin")):
        builds.append((ROOT, os.path.join(ROOT, "data"), {}))

    if len(builds) == 1:
        return builds[0]
    if len(builds) > 1:
        return _prompt_pick_build(builds)

    say("\nNo finished Fura3DXPlus build was found in this folder.")
    say("Run the main setup first (./setup.sh or setup.bat) to build the Linux/Windows/macOS port,")
    say("OR point to an already-built port folder from another directory (e.g. Fura3DXPlus-Export/).")
    while True:
        ans = ask("\nPath to an existing Fura3DXPlus-* build folder (Enter to browse, q to quit): ")
        if ans.lower() == "q":
            return None
        chosen = _inspect_build_path(ans or browse_folder() or "")
        if chosen:
            return chosen
        say("That folder does not contain a finished build with data/menu.bin. Try again or press q to quit.")


def _have_all_generated():
    return all(os.path.isfile(os.path.join(ROOT, f)) for f in REQUIRED_GEN)


# -------------------------------------------------------------------------------------------------- tool checks/install
def _find_venv_python():
    venv = os.path.join(ROOT, ".super3dx", "venv")
    for sub in (("Scripts", "python.exe"), ("bin", "python"), ("bin", "python3")):
        p = os.path.join(venv, *sub)
        if os.path.isfile(p):
            return p
    return None


def _missing_python_modules(py_exe):
    code = (
        "import importlib.util, sys\n"
        "mods = %r\n"
        "miss = [m for m in mods if importlib.util.find_spec(m) is None]\n"
        "print(','.join(miss))\n"
    ) % (list(REQ_MODULES),)
    try:
        r = subprocess.run([py_exe, "-c", code], capture_output=True, text=True, timeout=30)
        if r.returncode != 0:
            return list(REQ_MODULES)
        out = r.stdout.strip()
        return [m for m in out.split(",") if m]
    except OSError:
        return list(REQ_MODULES)


def ensure_python_venv(auto_yes=False):
    """Ensure a Python interpreter with converter packages (unicorn, capstone, Pillow, numpy) is ready.
    Returns the Python executable path to use, or None if the user declines or installation fails."""
    venv_py = _find_venv_python()
    if venv_py and not _missing_python_modules(venv_py):
        say("Python converter environment: %s (all packages present)" % os.path.relpath(venv_py, ROOT))
        return venv_py

    miss = _missing_python_modules(sys.executable)
    if not miss:
        say("Python converter packages: all present.")
        return sys.executable

    req = os.path.join(ROOT, "tools", "requirements.txt")
    say("\nMissing Python packages needed for source/physics generation: %s" % ", ".join(miss))
    if not _confirm("Create a local Python virtual environment in .super3dx/venv and install them now?", auto_yes):
        say("Skipped. Install them manually with:")
        say("  python3 -m venv .super3dx/venv && .super3dx/venv/bin/pip install -r tools/requirements.txt")
        return None

    venv_dir = os.path.join(ROOT, ".super3dx", "venv")
    if not venv_py:
        say("Creating virtual environment in %s ..." % os.path.relpath(venv_dir, ROOT))
        r = subprocess.run([sys.executable, "-m", "venv", venv_dir])
        if r.returncode != 0:
            say("\n[ERROR] Could not create .super3dx/venv.")
            if os.name != "nt":
                say("  On Debian/Ubuntu: sudo apt install python3-venv python3-pip")
                say("  On Fedora:        sudo dnf install python3-pip")
                say("  On Arch/CachyOS:  sudo pacman -S python-pip")
            return None
        venv_py = _find_venv_python()
        if not venv_py:
            say("[ERROR] Virtual environment created, but Python binary was not found inside %s." % venv_dir)
            return None

    say("Installing converter packages from tools/requirements.txt ...")
    r = subprocess.run([venv_py, "-m", "pip", "install", "-r", req])
    if r.returncode != 0 or _missing_python_modules(venv_py):
        say("\n[ERROR] Installing Python packages into .super3dx/venv failed.")
        return None

    say("Python virtual environment ready: %s" % os.path.relpath(venv_py, ROOT))
    return venv_py


def ensure_zig(py_exe, build_py, log, auto_yes=False):
    """Ensure c++filt or portable Zig is available for the physics recompiler."""
    if which("c++filt"):
        say("C++ demangler: system c++filt found.")
        return True
    zig_exe = os.path.join(ROOT, ".super3dx", "zig", "zig.exe" if os.name == "nt" else "zig")
    if os.path.isfile(zig_exe):
        say("C++ demangler: portable Zig ready (%s)." % os.path.relpath(zig_exe, ROOT))
        return True

    say("\nNeither `c++filt` nor portable Zig was found (needed by the physics recompiler).")
    if not _confirm("Download portable Zig (~45 MB, into .super3dx/zig) now?", auto_yes):
        say("Skipped. Install `binutils` (`c++filt`) or run `python build.py setup-zig`, then re-run.")
        return False

    rc = run_logged([py_exe, build_py, "setup-zig"], log)
    if rc:
        explain_failure(log, rc)
        return False
    return True


def _missing_dkp_components(root):
    exe = ".exe" if os.name == "nt" else ""
    checks = [
        ("devkitA64", os.path.join(root, "devkitA64", "bin", "aarch64-none-elf-gcc" + exe)),
        ("libnx", os.path.join(root, "libnx", "lib", "libnx.a")),
        ("switch-sdl2", os.path.join(root, "portlibs", "switch", "lib", "libSDL2.a")),
        ("switch-mesa", os.path.join(root, "portlibs", "switch", "include", "GLES2", "gl2.h")),
        ("switch-zlib", os.path.join(root, "portlibs", "switch", "include", "zlib.h")),
        ("switch-curl", os.path.join(root, "portlibs", "switch", "lib", "libcurl.a")),
        ("switch-tools", os.path.join(root, "tools", "bin", "elf2nro" + exe)),
    ]
    return [name for name, path in checks if not os.path.isfile(path)]


def _find_msys2_bash():
    for root in (os.environ.get("DEVKITPRO"), r"C:\devkitPro", r"C:\devkitpro"):
        if not root:
            continue
        bash = os.path.join(root, "msys2", "usr", "bin", "bash.exe")
        if os.path.isfile(bash):
            return root, bash
    return None, None


def ensure_devkitpro(auto_yes=False):
    """Find devkitPro + Switch portlibs, or interactively offer to install them."""
    candidates = []
    if os.environ.get("DEVKITPRO"):
        candidates.append(os.environ["DEVKITPRO"])
    candidates.append(LOCAL_DKP)
    if os.name == "nt":
        candidates.extend([r"C:\devkitPro", r"C:\devkitpro"])
    else:
        candidates.append("/opt/devkitpro")

    partial_root = None
    partial_missing = None
    for cand in candidates:
        if not cand or not os.path.isdir(cand):
            continue
        missing = _missing_dkp_components(cand)
        if not missing:
            say("devkitPro ready: %s" % cand)
            return True
        if partial_root is None:
            partial_root, partial_missing = cand, missing

    # Case 1: Windows MSYS2 devkitPro is installed, just missing Switch portlibs
    if os.name == "nt":
        dkp_root, bash = _find_msys2_bash()
        if bash:
            miss_list = ", ".join(partial_missing or SWITCH_DKP_PKGS)
            say("\ndevkitPro MSYS2 was found at %s, but these Switch components are missing: %s" % (dkp_root, miss_list))
            if _confirm("Install required Switch packages (%s) via devkitPro pacman now?" % " ".join(SWITCH_DKP_PKGS), auto_yes):
                r = subprocess.run([bash, "--login", "-c", "pacman -S --needed --noconfirm " + " ".join(SWITCH_DKP_PKGS)])
                if r.returncode == 0 and not _missing_dkp_components(dkp_root):
                    say("devkitPro Switch packages installed.")
                    return True
                say("[ERROR] pacman installation failed. Try running inside devkitPro MSYS2 manually:")
                say("  pacman -S %s" % " ".join(SWITCH_DKP_PKGS))
                return False
            say("Skipped. Install them inside devkitPro MSYS2 with: pacman -S %s" % " ".join(SWITCH_DKP_PKGS))
            return False

        say("\ndevkitPro was not found on this Windows PC.")
        say("Install devkitPro from: https://devkitpro.org/wiki/Getting_Started/devkitPro")
        say("Then open devkitPro MSYS2 and run:")
        say("  pacman -S %s" % " ".join(SWITCH_DKP_PKGS))
        return False

    # Case 2: Linux x86_64 — offer self-contained portable devkitPro download (no sudo needed)
    if platform.system() == "Linux" and platform.machine() in ("x86_64", "AMD64"):
        if partial_root:
            say("\ndevkitPro at %s is missing components: %s" % (partial_root, ", ".join(partial_missing)))
        else:
            say("\ndevkitPro Switch toolchain was not found.")
        if _confirm("Download portable devkitPro (~250 MB: devkitA64, libnx, switch-sdl2, switch-mesa, switch-zlib, switch-curl)\n"
                    "into platform/switch/.devkitpro/ now?", auto_yes):
            builder = os.path.join(ROOT, "platform", "switch", "build_switch.py")
            r = subprocess.run([sys.executable, builder, "setup-dkp"], cwd=ROOT)
            if r.returncode == 0 and not _missing_dkp_components(LOCAL_DKP):
                say("Portable devkitPro ready: %s" % LOCAL_DKP)
                return True
            say("[ERROR] Portable devkitPro setup failed (check your internet connection and retry).")
            return False
        say("Skipped. You can install devkitPro manually (https://devkitpro.org/wiki/Getting_Started/devkitPro)")
        say("or run: python3 platform/switch/build_switch.py setup-dkp")
        return False

    # Case 3: Linux (non-x86_64) or macOS with dkp-pacman installed
    dkp_pacman = which("dkp-pacman")
    if dkp_pacman:
        miss_list = ", ".join(partial_missing or SWITCH_DKP_PKGS)
        say("\ndkp-pacman is installed, but these Switch components are missing: %s" % miss_list)
        if _confirm("Run `sudo dkp-pacman -S --needed %s` now?" % " ".join(SWITCH_DKP_PKGS), auto_yes):
            r = subprocess.run(["sudo", dkp_pacman, "-S", "--needed"] + SWITCH_DKP_PKGS)
            if r.returncode == 0:
                return True
            say("[ERROR] dkp-pacman failed.")
            return False
        return False

    say("\ndevkitPro was not found. Install devkitPro from:")
    say("  https://devkitpro.org/wiki/Getting_Started/devkitPro")
    say("Then install the Switch packages:")
    say("  dkp-pacman -S %s" % " ".join(SWITCH_DKP_PKGS))
    return False


def _sync_dir(src_dir, dst_dir):
    """Copy src_dir into dst_dir, skipping files that already match by size and mtime."""
    os.makedirs(dst_dir, exist_ok=True)
    copied = 0
    skipped = 0
    for dp, _, fns in os.walk(src_dir):
        rel = os.path.relpath(dp, src_dir)
        out_dp = dst_dir if rel == "." else os.path.join(dst_dir, rel)
        os.makedirs(out_dp, exist_ok=True)
        for fn in fns:
            s = os.path.join(dp, fn)
            d = os.path.join(out_dp, fn)
            try:
                st = os.stat(s)
                if os.path.isfile(d):
                    dt = os.stat(d)
                    if dt.st_size == st.st_size and int(dt.st_mtime) == int(st.st_mtime):
                        skipped += 1
                        continue
            except OSError:
                pass
            shutil.copy2(s, d)
            copied += 1
    return copied, skipped


def run(build_py, jobs=None, build_path=None, auto_yes=False):
    total = 5
    say("")
    say("Fura3DXPlus setup for Nintendo Switch")
    say("Reuses an already-built desktop port (Linux/Windows/macOS) so you don't have to")
    say("re-run the full asset conversion, and offers to install any missing build tools.")

    # 1 ------------------------------------------------------------------------------------------------------------
    step(1, total, "find your already-built Fura3DXPlus port")
    chosen = choose_existing_build(build_path)
    if not chosen:
        return 1
    folder, data_dir, info = chosen
    region = info.get("region", "Unknown")
    say("Using build: %s (region: %s)" % (folder, region))
    say("Converted data: %s" % data_dir)

    same_repo = os.path.commonpath([os.path.realpath(ROOT), os.path.realpath(folder)]) == os.path.realpath(ROOT)
    other_builds = _scan_builds_in(ROOT)
    need_gensrc = (not _have_all_generated()) or (not same_repo) or (len(other_builds) > 1)

    # 2 ------------------------------------------------------------------------------------------------------------
    step(2, total, "check and install required build tools")
    log = os.path.join(ROOT, "build", "logs", "setup-switch-%s.txt" % time.strftime("%Y%m%d-%H%M%S"))
    py_exe = sys.executable
    if need_gensrc:
        py_exe = ensure_python_venv(auto_yes)
        if not py_exe:
            return 1
        if not ensure_zig(py_exe, build_py, log, auto_yes):
            return 1
    else:
        say("Generated C sources already present; skipping Python venv / Zig check.")

    if not ensure_devkitpro(auto_yes):
        return 1

    # 3 ------------------------------------------------------------------------------------------------------------
    step(3, total, "verify generated C sources and physics")
    regenerated_phys = False
    if not need_gensrc:
        say("Generated C sources and physics in src/ are already present for this build; skipping gensrc.")
    else:
        if not _have_all_generated():
            say("Some v1.1.2 generated C headers or src/phys/phys_rc.c are missing in this repo.")
        else:
            say("Regenerating C sources + phys.img so the Switch NRO matches the selected build.")
        game = info.get("game_dir")
        if not game or not os.path.isfile(os.path.join(game, "main")):
            say("\nTo generate the matching C headers and physics (fast — does NOT redo asset conversion),")
            say("point to your WMMT 3DX+ arcade dump folder (the one with `main` and `data/`):")
            game = None
            while not game:
                a = ask("Arcade dump folder (Enter to browse, q to quit): ")
                if a.lower() == "q":
                    return 1
                game = game_from(a or browse_folder() or "")
        say("Running fast source + physics generation (log: %s)..." % os.path.relpath(log, ROOT))
        rc = run_logged([py_exe, build_py, "gensrc", game], log)
        if rc:
            explain_failure(log, rc)
            return 1
        regenerated_phys = True

    # 4 ------------------------------------------------------------------------------------------------------------
    step(4, total, "compile Nintendo Switch NRO (Fura3DXPlus.nro)")
    rc = run_logged([py_exe, build_py, "switch"], log)
    if rc:
        say("\nSwitch compilation failed. See log: %s" % log)
        return 1

    nro_src = os.path.join(ROOT, "platform", "switch", "Fura3DXPlus.nro")
    if not os.path.isfile(nro_src):
        say("\nERROR: Expected compiled NRO not found at %s" % nro_src)
        return 1

    # 5 ------------------------------------------------------------------------------------------------------------
    step(5, total, "stage SD card folder (output-switch/)")
    out_dir = os.path.join(ROOT, "output-switch", "switch", "Fura3DXPlus")
    out_data = os.path.join(out_dir, "data")
    os.makedirs(out_data, exist_ok=True)

    shutil.copy2(nro_src, os.path.join(out_dir, "Fura3DXPlus.nro"))
    say("Staging converted data from %s ..." % data_dir)
    copied, skipped = _sync_dir(data_dir, out_data)
    say("  data files: %d copied, %d already up to date" % (copied, skipped))

    # Always keep data/phys.img synchronized with the exact phys_rc.c compiled into the NRO.
    root_phys_img = os.path.join(ROOT, "data", "phys.img")
    if regenerated_phys and os.path.isfile(root_phys_img):
        shutil.copy2(root_phys_img, os.path.join(out_data, "phys.img"))
        say("  updated data/phys.img to match the newly compiled NRO.")

    if not os.path.isfile(os.path.join(out_data, "menu.bin")):
        say("\n[WARNING] %s was not found! The game will not boot without a complete converted data/ folder." % os.path.join(out_data, "menu.bin"))

    say("")
    say("=" * 78)
    say("DONE! Nintendo Switch build ready:")
    say("  %s" % out_dir)
    say("")
    say("Copy the contents of:")
    say("  %s" % os.path.join(ROOT, "output-switch"))
    say("to the root of your Switch SD card (sdmc:/), or move Fura3DXPlus.nro + data/")
    say("into any folder on sdmc:/ (the NRO finds data/ and save/ automatically).")
    say("Launch via Title Takeover (hold R while opening any installed title) for Full RAM mode.")
    say("Never share output-switch/ or data/ — they contain your converted game data.")
    say("=" * 78)
    return 0


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description="Guided Nintendo Switch setup for Fura3DXPlus")
    ap.add_argument("build_path", nargs="?", help="optional path to an existing Fura3DXPlus-* desktop build")
    ap.add_argument("-y", "--yes", dest="auto_yes", action="store_true", help="auto-accept tool installation prompts")
    a = ap.parse_args()
    sys.exit(run(os.path.join(ROOT, "build.py"), None, a.build_path, a.auto_yes))
