#!/usr/bin/env python3
"""Builds the player. One script for Windows, Linux (also the Raspberry Pi) and macOS: Python 3.9+ and a C compiler, no WSL.

    python build.py                              the guided setup: installs what it can, asks where your game is, builds, says where it is
    python build.py update                       check GitHub for a newer version and install it (the guided setup does this first, too)
    python build.py doctor                       what is installed, what is missing and how to get it
    python build.py data <arcade root>           gen + convert: the tables, the recompiled physics and the game's data (data/)
    python build.py exe [--target T] [--cc CC]   the player: build/<target>/Fura3DXPlus[.exe]
    python build.py package [--target T]         build/<target>/ with the player, its libraries, data/ and play.bat/play.sh, to zip up
    python build.py all <arcade root>            data, exe and package in one go
    python build.py test [--platforms linux,switch]  the test version, beside the installed game: output/test/ (docs/dev/TEST_VERSION.md)
    python build.py switch                       Switch homebrew: platform/switch/Fura3DXPlus.nro (needs devkitPro, see docs/SWITCH.md)
    python build.py switch-setup [build folder]  guided Switch setup reusing an already-built desktop port (./scripts/setup-switch.sh)

Targets: `windows` (default on Windows), `linux` (default on Linux; the Raspberry Pi 5 is the same build, made on the Pi or
with --target pi from another machine with a sysroot, see docs/PI.md), `macos` (default on macOS: the same GLES2 sources over
a desktop OpenGL 2.1 context, platform/macos/gl_mac.c).

Compilers, in the order tried unless you pass --cc: for windows `zig cc` (one download from ziglang.org, no installer; `python
build.py setup-zig` fetches it into .super3dx/), then mingw-w64's x86_64-w64-mingw32-gcc (MSYS2, or Linux); for linux and macos
gcc or clang (macOS: the Xcode command line tools' clang).
The Windows build also needs the SDL2 development files for mingw (`python build.py setup-sdl2`, or SDL2_DIR=<...>/x86_64-w64-mingw32).
zlib and the OpenGL ES headers are in third_party/ and need nothing installed.
"""
import argparse
import concurrent.futures
import glob
import hashlib
import os
import platform
import re
import shutil
import subprocess
import sys
import tarfile
import urllib.request
import zipfile

ROOT = os.path.dirname(os.path.abspath(__file__))
OUTPUT_DIR = os.path.join(ROOT, "output")
DATA_DIR = os.path.join(OUTPUT_DIR, "data")
TOOLS = os.path.join(ROOT, ".super3dx")  # downloaded toolchain pieces (git-ignored)
sys.path.insert(0, os.path.join(ROOT, "tools"))
from setupkit import ask, yes, step, run_logged, explain_failure, find_game, game_from, browse_folder, ISSUES  # noqa: E402  (the guided setups' shared helpers)
import gemballa  # noqa: E402  (the Export version's Gemballa cars from a Japan dump, issue 79)
sys.path.insert(0, os.path.join(ROOT, "tools", "recomp"))
import mkrcfn  # noqa: E402  (src/phys/rc_fn.h: the physics functions the port overrides, found by name in phys_rc.c)
SDL_VER = "2.30.9"
ZIG_VER = "0.17.1"
ZIG = {  # (url, sha256) from ziglang.org/download/index.json
    "x86_64-windows": ("https://ziglang.org/download/%s/zig-x86_64-windows-%s.zip" % (ZIG_VER, ZIG_VER), "b03f477a1943673e02aca0f570e8030dffd536ce1f45cbc4d3326ec31159562e"),
    "x86_64-linux": ("https://ziglang.org/download/%s/zig-x86_64-linux-%s.tar.xz" % (ZIG_VER, ZIG_VER), "3581863e3cbcfd0fce0efc682ce7e9e93da96668a977791d356a26d2a7e9b17a"),
    "aarch64-linux": ("https://ziglang.org/download/%s/zig-aarch64-linux-%s.tar.xz" % (ZIG_VER, ZIG_VER), "a1546d5646eb184437918d6635ca6b762a0e889eac09cef720ee7a1ed3fe7795"),
    "x86_64-macos": ("https://ziglang.org/download/%s/zig-x86_64-macos-%s.tar.xz" % (ZIG_VER, ZIG_VER), "9af07b20319fbd0c92ee46ad23e81d6a782b1aaea2cfb8dcbff35f1d2c7ddbb7"),
    "aarch64-macos": ("https://ziglang.org/download/%s/zig-aarch64-macos-%s.tar.xz" % (ZIG_VER, ZIG_VER), "75f1bc7a1e9852f17ec9a0c1895f767c4ec56d46bc8a834920eece1d0359dd8d"),
}
SRCS = ("platform/sdl2/main_sdl.c platform/sdl2/wheel.c platform/sdl2/bgm.c platform/sdl2/movie.c src/app.c src/render.c src/hud.c src/car.c src/collide.c src/cmapphys.c src/sound.c "
        "src/anm.c src/menu.c src/bind.c src/lights.c src/spark.c src/stagefx.c src/trail.c src/haptic.c src/ffb.c src/net.c src/vs_host.c src/nat.c src/http.c src/cardkey.c src/tarank.c src/lobby.c src/stun.c src/punch.c src/savedata.c src/s3mod.c src/anytext.c src/toogg.c src/music.c src/livery.c src/ztnx_ipc.c src/title.c src/ghost.c src/ai.c src/dlc.c src/cardlc.c src/track.c src/freecam.c src/camhit.c src/capture.c src/replay.c src/pose.c src/phys/rc_runtime.c").split()
GENERATED = ["src/phys/phys_rc.c", "src/phys/rc_addr.h", "src/cardb.h"]


def say(*a):
    print(*a, flush=True)


def die(msg):
    sys.exit("build.py: " + msg)


def which(*names):
    for n in names:
        p = shutil.which(n)
        if p:
            return p
    return None


# --------------------------------------------------------------------------------------------- downloads (setup-*)
def _sha_ok(path, sha256):
    if not sha256:
        return True
    with open(path, "rb") as f:
        return hashlib.sha256(f.read()).hexdigest() == sha256


def _fetch_with_system_tool(url, part):
    """Python's own HTTPS can fail on a PC whose certificates it cannot see (an antivirus that inspects HTTPS, a company proxy, a missing root
    certificate: "CERTIFICATE_VERIFY_FAILED", issue 10). Windows' own downloaders use the system's certificates: try them. True when it worked."""
    cmds = []
    if shutil.which("curl"):  # (curl.exe ships with Windows 10 and later, and is on most Linux and Mac systems; its own progress bar shows)
        cmds.append(["curl", "-L", "--fail", "--progress-bar", "--connect-timeout", "30", "--speed-limit", "1000", "--speed-time", "60", "-o", part, url])
    if os.name == "nt":
        ps = shutil.which("powershell")
        if ps:
            cmds.append([ps, "-NoProfile", "-Command",
                         "[Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12; "
                         "$ProgressPreference = 'SilentlyContinue'; Invoke-WebRequest -UseBasicParsing -Uri '%s' -OutFile '%s'" % (url, part)])
    for c in cmds:
        say("  trying %s..." % ("curl" if c[0] == "curl" else "PowerShell (no progress shown; it can take a few minutes)"))
        try:
            if subprocess.run(c, stdout=subprocess.DEVNULL, stderr=None if c[0] == "curl" else subprocess.DEVNULL, timeout=1800).returncode == 0 and os.path.getsize(part) > 0:
                return True
        except (OSError, subprocess.SubprocessError):
            pass
        try:
            os.remove(part)
        except OSError:
            pass
    return False


def copy_with_bar(r, f, name):
    """a download's bytes from the response r into f, with a progress bar: done and total size, speed, time left"""
    import time
    from setupkit import _fmt_size, _fmt_time
    try:
        size = int(r.headers.get("Content-Length") or 0)
    except (ValueError, AttributeError):
        size = 0
    bar = Bar(name)
    t0, got, shown = time.time(), 0, 0.0
    while True:
        b = r.read(1 << 16)
        if not b:
            break
        f.write(b)
        got += len(b)
        now = time.time()
        if now - shown >= 0.25:
            shown = now
            speed = got / max(0.001, now - t0)
            extra = "%s%s, %s/s" % (_fmt_size(got), (" of " + _fmt_size(size)) if size else "", _fmt_size(speed))
            if size and speed > 0:
                extra += ", %s left" % _fmt_time((size - got) / speed)
            bar.update(got / size if size else 0.0, extra=extra)
    if size and got < size:
        bar.clear()
        raise OSError("the download stopped at %s of %s" % (_fmt_size(got), _fmt_size(size)))
    bar.update(1.0, extra="%s in %s" % (_fmt_size(got), _fmt_time(time.time() - t0)))
    bar.done()


def download(url, dest, sha256=None):
    os.makedirs(os.path.dirname(dest), exist_ok=True)
    if os.path.isfile(dest) and _sha_ok(dest, sha256):  # (saved there by hand, from a browser)
        say("using the file already there:", dest)
        return
    say("downloading", url)
    part = dest + ".part"
    try:
        with urllib.request.urlopen(url, timeout=60) as r, open(part, "wb") as f:
            copy_with_bar(r, f, os.path.basename(dest))
    except OSError as e:  # (URLError, timeouts, a full disk, a refused write are all OSErrors)
        say("Python could not download it (%s); trying the system's downloader" % e)
        if not _fetch_with_system_tool(url, part):
            die("could not download %s\n  (%s)\n  Check your internet connection (a firewall, VPN or proxy can block it) and run this again.\n"
                "  If it says CERTIFICATE_VERIFY_FAILED, an antivirus or proxy is intercepting HTTPS: switch it off for a moment, or use another network.\n"
                "  Or download that file yourself, in a browser, and save it as exactly this name:\n    %s" % (url, e, dest))
    if not _sha_ok(part, sha256):
        os.remove(part)
        die("the download's SHA-256 is not the expected one (%s): try again" % os.path.basename(dest))
    os.replace(part, dest)


def setup_zig():
    arch = {"amd64": "x86_64", "x86_64": "x86_64", "arm64": "aarch64", "aarch64": "aarch64"}.get(platform.machine().lower())
    os_ = {"Windows": "windows", "Linux": "linux", "Darwin": "macos"}.get(platform.system())
    if not arch or not os_ or "%s-%s" % (arch, os_) not in ZIG:
        die("no Zig download for this machine: install a C compiler instead (see docs/BUILDING.md)")
    url, sha = ZIG["%s-%s" % (arch, os_)]
    dest = os.path.join(TOOLS, os.path.basename(url))
    out = os.path.join(TOOLS, "zig")
    if not glob.glob(os.path.join(out, "zig*")):
        download(url, dest, sha)
        tmp = os.path.join(TOOLS, "zig.tmp")
        shutil.rmtree(tmp, ignore_errors=True)
        (zipfile.ZipFile(dest) if dest.endswith(".zip") else tarfile.open(dest)).extractall(tmp)
        inner = os.path.join(tmp, os.listdir(tmp)[0])
        shutil.rmtree(out, ignore_errors=True)
        shutil.move(inner, out)
        shutil.rmtree(tmp, ignore_errors=True)
        os.remove(dest)
    say("zig:", find_zig())


def find_zig():
    exe = "zig.exe" if os.name == "nt" else "zig"
    p = os.path.join(TOOLS, "zig", exe)
    return p if os.path.isfile(p) else which("zig")


def setup_sdl2():
    out = os.path.join(TOOLS, "SDL2-%s" % SDL_VER)
    if not os.path.isdir(out):
        url = "https://github.com/libsdl-org/SDL/releases/download/release-%s/SDL2-devel-%s-mingw.zip" % (SDL_VER, SDL_VER)
        dest = os.path.join(TOOLS, "sdl2-mingw.zip")
        # (a zip saved by hand under the name it has on the download page counts too)
        by_hand = sorted(glob.glob(os.path.join(TOOLS, "SDL2-devel-*mingw*.zip")))
        if by_hand and not os.path.isfile(dest):
            dest = by_hand[-1]
        download(url, dest)
        try:
            zipfile.ZipFile(dest).extractall(TOOLS)
        except zipfile.BadZipFile:
            os.remove(dest)
            die("%s is not a complete zip (the download was cut off): it was removed, run this again" % dest)
        os.remove(dest)
    say("SDL2 (mingw):", sdl2_mingw())


ANGLE_DLLS = ["libEGL.dll", "libGLESv2.dll", "vulkan-1.dll"]  # (vulkan-1.dll: ANGLE over Vulkan loads it only from the program's folder)


def sdl2_mingw():
    if os.environ.get("SDL2_DIR"):
        return os.environ["SDL2_DIR"]
    for pat in (os.path.join(TOOLS, "SDL2-*", "x86_64-w64-mingw32"), "/opt/mt3dx/win/SDL2-*/x86_64-w64-mingw32", "/usr/x86_64-w64-mingw32"):
        m = sorted(glob.glob(pat))
        if m and os.path.isdir(os.path.join(m[-1], "include")):
            return m[-1]
    return None


# ------------------------------------------------------------------------------------------------------- compile
class Toolchain:
    """a compiler command (a list), what it makes for, and the flags that depend on it"""

    def __init__(self, target, cc=None):
        self.target = target
        self.kind = None
        if target == "windows":
            if cc:
                self.cc = cc.split()
            elif find_zig():
                self.cc = [find_zig(), "cc", "-target", "x86_64-windows-gnu"]
            elif which("x86_64-w64-mingw32-gcc-posix", "x86_64-w64-mingw32-gcc"):
                self.cc = [which("x86_64-w64-mingw32-gcc-posix", "x86_64-w64-mingw32-gcc")]
            else:
                die("no compiler for Windows: `python build.py setup-zig` (or install mingw-w64, see docs/BUILDING.md)")
            self.kind = "zig" if "zig" in os.path.basename(self.cc[0]).lower() else "gcc"
        else:
            if cc:
                self.cc = cc.split()
            elif target == "macos":
                found = which("clang", "cc")
                if not found:
                    die("no C compiler: install the Xcode command line tools (xcode-select --install)")
                self.cc = [found]
            elif target == "pi" and os.environ.get("SYSROOT"):
                self.cc = [(os.environ.get("CROSS", "aarch64-linux-gnu") + "-gcc")]
            else:
                found = which("gcc", "cc", "clang")
                if not found:
                    die("no C compiler: install gcc or clang (see docs/BUILDING.md)")
                self.cc = [found]
            self.kind = "gcc"


def newer(src, dst):
    return not os.path.exists(dst) or os.path.getmtime(src) > os.path.getmtime(dst)


def depfile_deps(d):
    """the files a compiler -MMD .d file lists (its target dropped), or None when there is no readable .d"""
    try:
        text = open(d, encoding="utf-8", errors="replace").read()
    except OSError:
        return None
    text = text.replace("\\\n", " ")
    _, _, rest = text.partition(": ")
    return [p.replace("\\ ", " ") for p in re.split(r"(?<!\\)\s+", rest.strip()) if p]


def run(cmd, **kw):
    try:
        r = subprocess.run(cmd, **kw)
    except OSError as e:
        die("could not start %s: %s" % (cmd[0], e))
    if r.returncode:
        die("a build command failed (exit code %d): %s ...\n  The compiler's or tool's own message is just above this line." % (r.returncode, " ".join(str(c) for c in cmd[:4])))


def gl_names():
    """the OpenGL ES functions the game calls: its sources' gl* words that the GLES2 headers declare"""
    declared = set()
    for h in glob.glob(os.path.join(ROOT, "third_party", "khronos", "GLES2", "*.h")):
        declared |= set(re.findall(r"\b(gl[A-Z]\w*)\s*\(", open(h, encoding="utf-8", errors="replace").read()))
    used = set()
    for s in SRCS:
        used |= set(re.findall(r"\b(gl[A-Z]\w*)\b", open(os.path.join(ROOT, s), encoding="utf-8", errors="replace").read()))
    return sorted(used & declared)


def build_exe(target, cc, opt, jobs, lite=False):
    for f in GENERATED:
        if not os.path.isfile(os.path.join(ROOT, f)):
            die("missing %s: run `python build.py data <arcade root>` first (the tables and the recompiled physics are made from your copy of the game)" % f)
    mkrcfn.ensure(ROOT)
    tc = Toolchain(target, cc)
    win = target == "windows"
    mac = target == "macos"
    out = os.path.join(ROOT, "build", target + ("-lite" if lite else ""))
    obj = os.path.join(out, "obj")
    os.makedirs(obj, exist_ok=True)
    inc = ["-Isrc", "-Isrc/phys", "-Iplatform/sdl2", "-Ithird_party/stb", "-Ithird_party/zlib", "-Ithird_party/khronos"]
    flags = [opt, "-std=gnu99", "-Wall", "-Wno-unused-function", "-ffp-contract=off", "-DRC_FPT=double", "-DWMMT_EGL"]
    if lite:
        flags += ["-DFURA_LITE"]
    if mac:
        flags += ["-DWMMT_MACOS"]
    bin_base = "Fura3DXPlusLite" if lite else "Fura3DXPlus"
    link = []
    if win:
        sdl = sdl2_mingw()
        if not sdl:
            die("no SDL2 development files for mingw: `python build.py setup-sdl2` (or set SDL2_DIR)")
        flags += ["-D__USE_MINGW_ANSI_STDIO=1", "-DWMMT_WIN", "-DGL_APICALL=", "-D_POSIX_THREAD_SAFE_FUNCTIONS", "-D_FILE_OFFSET_BITS=64",
                  "-include", "platform/sdl2/winport.h", "-Iplatform/sdl2/winshim", "-I" + os.path.join(sdl, "include", "SDL2")]
        if os.environ.get("WMMT_NO_AUTO_ANGLE"):  # a build that keeps the driver's own OpenGL ES on AMD graphics (they start on ANGLE otherwise)
            flags.append("-DWMMT_NO_AUTO_ANGLE")
        link = ["-L" + os.path.join(sdl, "lib"), "-lmingw32", "-lSDL2main", "-lSDL2", "-lm", "-lws2_32", "-ladvapi32"]
        # what the static SDL2 itself needs from Windows (MinGW links most of these by default, Zig does not)
        link += ["-luser32", "-lgdi32", "-lwinmm", "-limm32", "-lversion", "-lsetupapi", "-lole32", "-loleaut32", "-lcfgmgr32", "-lshell32", "-luuid"]
        if tc.kind == "gcc":
            link += ["-static-libgcc", "-Wl,-Bstatic,--whole-archive", "-lwinpthread", "-Wl,--no-whole-archive,-Bdynamic"]
        exe = os.path.join(out, bin_base + ".exe")
    else:
        flags += ["-fPIC"]
        if target == "pi":
            flags += ["-mcpu=cortex-a76"] if platform.machine().lower() not in ("aarch64", "arm64") or os.environ.get("SYSROOT") else []
        env = dict(os.environ)
        sysroot = os.environ.get("SYSROOT")
        if sysroot:
            flags += ["--sysroot=" + sysroot]
            env["PKG_CONFIG_SYSROOT_DIR"] = sysroot
            env["PKG_CONFIG_LIBDIR"] = "%s/usr/lib/aarch64-linux-gnu/pkgconfig:%s/usr/share/pkgconfig" % (sysroot, sysroot)
        pkg = which("pkg-config")
        sdlc = sdll = None
        if pkg:
            r = subprocess.run([pkg, "--cflags", "--libs", "sdl2"], capture_output=True, text=True, env=env)
            if r.returncode == 0:
                parts = r.stdout.split()
                sdlc = [p for p in parts if p.startswith(("-I", "-D"))]
                sdll = [p for p in parts if not p.startswith(("-I", "-D"))]
        if sdlc is None and which("sdl2-config"):
            sdlc = subprocess.run(["sdl2-config", "--cflags"], capture_output=True, text=True).stdout.split()
            sdll = subprocess.run(["sdl2-config", "--libs"], capture_output=True, text=True).stdout.split()
        if sdlc is None:
            die("SDL2 development files not found: install libsdl2-dev (and libegl1-mesa-dev, libgles2-mesa-dev), see docs/BUILDING.md")
        flags += sdlc
        if mac:
            link = sdll + ["-framework", "OpenGL", "-lm"]  # (no EGL/GLESv2: platform/macos/gl_mac.c)
        else:
            link = sdll + ["-lEGL", "-lGLESv2", "-lm", "-lpthread", "-ldl"]
        if sysroot:
            link = ["--sysroot=" + sysroot] + link  # (the link too: libm.so's script names /lib/... inside the sysroot)
        exe = os.path.join(out, bin_base)
    cflags = flags + inc
    key = " ".join(tc.cc + cflags)
    kf = os.path.join(out, "cflags.txt")
    if not os.path.exists(kf) or open(kf).read() != key:
        for o in glob.glob(os.path.join(obj, "*.o")):
            os.remove(o)
        open(kf, "w").write(key)

    jobs_list = []  # (source, object, extra flags)
    phys = os.path.join(obj, "phys_rc.o")
    shared_phys = os.path.join(ROOT, "build", target, "obj", "phys_rc.o")
    phys_in = [f for f in (os.path.join(ROOT, "src", "phys", n) for n in ("phys_rc.c", "rc_runtime.h", "rc_fn.h")) if os.path.isfile(f)]
    if lite and any(newer(f, phys) for f in phys_in):
        if os.path.isfile(shared_phys) and not any(newer(f, shared_phys) for f in phys_in):
            shutil.copy2(shared_phys, phys)
    if any(newer(f, phys) for f in phys_in):
        say("compiling the arcade physics (a minute or two)...")
        jobs_list.append(("src/phys/phys_rc.c", phys, ["-w"]))
    objs = [phys]
    hdrs = glob.glob(os.path.join(ROOT, "src", "*.h")) + glob.glob(os.path.join(ROOT, "platform", "sdl2", "*.h")) + glob.glob(os.path.join(ROOT, "src", "phys", "*.h"))
    newest_hdr = max(os.path.getmtime(h) for h in hdrs)
    newest_zhdr = max([os.path.getmtime(h) for h in glob.glob(os.path.join(ROOT, "third_party", "zlib", "*.h"))] or [0])
    zl = sorted(glob.glob(os.path.join(ROOT, "third_party", "zlib", "*.c")))
    mac_srcs = ["platform/macos/gl_mac.c"] if mac else []  # (the GLES2-over-desktop-GL layer)
    src_list = [s for s in SRCS if not (lite and s in ("src/ai.c", "src/dlc.c", "src/cardlc.c", "src/track.c", "src/collide.c", "src/cmapphys.c", "src/freecam.c", "src/camhit.c", "src/capture.c", "src/replay.c", "src/toogg.c", "src/music.c", "src/livery.c"))]
    for s in src_list + mac_srcs + [os.path.relpath(z, ROOT).replace(os.sep, "/") for z in zl]:
        o = os.path.join(obj, s.replace("/", "_") + ".o")
        objs.append(o)
        if not os.path.exists(o) or newer(os.path.join(ROOT, s), o):
            stale = True
        else:  # the headers it includes, from its .d (-MMD); without one, any header newer than it (the old rule)
            deps = depfile_deps(o[:-2] + ".d")
            mt = os.path.getmtime(o)
            if deps is None:
                stale = mt < (newest_zhdr if s.startswith("third_party") else newest_hdr)
            else:
                stale = any(not os.path.exists(d) or os.path.getmtime(d) > mt for d in (p if os.path.isabs(p) else os.path.join(ROOT, p) for p in deps))
        if stale:
            jobs_list.append((s, o, ["-w"] if s.startswith("third_party") else []))

    if win or mac:  # GL: every gl* function the game calls, as a jump through a pointer filled at start (gl_load, after the context)
        names = gl_names()
        tramp, load = os.path.join(out, "gl_tramp" + (".S" if win else ".s")), os.path.join(out, "gl_load.c")
        with open(tramp, "w", newline="\n") as f:
            f.write("/* generated by build.py: GL entry points as trampolines */\n.text\n.p2align 2\n")
            if mac:
                arm = platform.machine().lower() in ("arm64", "aarch64")
                for n in names:
                    f.write(".globl _%s\n_%s:\n" % (n, n))
                    if arm:  # (macOS' assembler wants the C symbol's leading underscore)
                        f.write("\tadrp x16, _p_%s@PAGE\n\tldr x16, [x16, _p_%s@PAGEOFF]\n\tbr x16\n" % (n, n))
                    else:
                        f.write("\tjmp *_p_%s(%%rip)\n" % n)
                f.write(".data\n")
                for n in names:
                    f.write(".globl _p_%s\n.p2align 3\n_p_%s: .quad 0\n" % (n, n))
            else:
                for n in names:
                    f.write(".globl %s\n%s:\n\tjmp *p_%s(%%rip)\n" % (n, n, n))
                f.write(".bss\n")
                for n in names:
                    f.write(".globl p_%s\np_%s: .quad 0\n" % (n, n))
        with open(load, "w", newline="\n") as f:
            f.write("/* generated by build.py */\n#include <SDL.h>\n")
            if mac:
                f.write("void *wmmt_mac_gl_lookup(const char *name);\n")
            for n in names:
                f.write("extern void *p_%s;\n" % n)
            f.write("int gl_load(void) {\n  int missing = 0;\n")
            for n in names:
                if mac:
                    f.write('  p_%s = wmmt_mac_gl_lookup("%s");\n' % (n, n))
                else:
                    f.write('  if (!(p_%s = SDL_GL_GetProcAddress("%s"))) { missing++; if (missing < 6) SDL_Log("GL: no %s"); }\n' % (n, n, n))
            f.write("  return missing;\n}\n")
        jobs_list.append((tramp, os.path.join(obj, "gl_tramp.o"), []))
        jobs_list.append((load, os.path.join(obj, "gl_load.o"), []))
        objs += [os.path.join(obj, "gl_tramp.o"), os.path.join(obj, "gl_load.o")]

    def compile_one(job):
        s, o, extra = job
        src = s if os.path.isabs(s) else os.path.join(ROOT, s)
        cmd = tc.cc + ["-c", src, "-o", o] if src.lower().endswith(".s") else tc.cc + cflags + extra + ["-MMD", "-MF", o[:-2] + ".d", "-c", src, "-o", o]  # (an assembly file takes none of the C flags; C ones write their header list to a .d)
        r = subprocess.run(cmd, cwd=ROOT, capture_output=True, text=True)
        return s, r

    say("%s: %d files to compile with %s" % (target, len(jobs_list), " ".join(tc.cc)))
    with concurrent.futures.ThreadPoolExecutor(max_workers=jobs) as ex:
        failed = False
        for s, r in ex.map(counting(compile_one, len(jobs_list)), jobs_list):
            if r.returncode:
                failed = True
                sys.stderr.write("--- %s\n%s%s\n" % (s, r.stdout, r.stderr))
            elif r.stderr.strip() and "-Wall" in " ".join(cflags):
                pass
        if failed:
            die("compile errors above")
    cmd = tc.cc + [o for o in objs] + ["-o", exe] + link
    run(cmd, cwd=ROOT)
    if win:
        shutil.copyfile(os.path.join(sdl2_mingw(), "bin", "SDL2.dll"), os.path.join(out, "SDL2.dll"))
        for f in ANGLE_DLLS:  # the OpenGL ES fallback for PCs whose driver has none (third_party/angle)
            shutil.copyfile(os.path.join(ROOT, "third_party", "angle", f), os.path.join(out, f))
    say("built", exe)
    return exe


# -------------------------------------------------------------------------------------------------------- package
def make_mods(game_dir):
    """the game folder's mods/ (tools/modkit.py): its folders, READMEs and templates; the player's files in it stay"""
    sys.path.insert(0, os.path.join(ROOT, "tools"))
    try:
        import modkit
        modkit.make_mods(game_dir, os.path.join(game_dir, "data"))
    except Exception as e:  # (no mods folder is no reason to fail a build)
        say("mods folder not made: %s" % e)


def package(target, lite=False):
    """Stage the built player for `target` into output/[lite/]<target>/ without duplicating output/data/."""
    bin_base = "Fura3DXPlusLite" if lite else "Fura3DXPlus"
    title = "Fura3DXPlus Lite" if lite else "Fura3DXPlus"
    out = os.path.join(ROOT, "build", target + ("-lite" if lite else ""))
    exe = os.path.join(out, bin_base + (".exe" if target == "windows" else ""))
    if not os.path.isfile(exe):
        die("no player: python build.py exe --target %s%s" % (target, " --lite" if lite else ""))
    os.makedirs(OUTPUT_DIR, exist_ok=True)
    os.makedirs(os.path.join(OUTPUT_DIR, "save"), exist_ok=True)
    pk = os.path.join(OUTPUT_DIR, "lite", target) if lite else os.path.join(OUTPUT_DIR, target)
    os.makedirs(pk, exist_ok=True)
    rel_up = "../.." if lite else ".."
    win_up = "..\\.." if lite else ".."
    if target == "windows":
        shutil.copy2(exe, os.path.join(pk, bin_base + ".exe"))
        shutil.copy2(os.path.join(out, "SDL2.dll"), os.path.join(pk, "SDL2.dll"))
        for f in ANGLE_DLLS:
            shutil.copy2(os.path.join(out, f), os.path.join(pk, f))
        open(os.path.join(pk, "play.bat"), "w", newline="\r\n").write(
            '@echo off\nrem Launches %s using the shared output\\data and output\\save folders.\n'
            'cd /d "%%~dp0"\nif not exist "%s\\save" mkdir "%s\\save"\n'
            '%s.exe "%%~dp0%s\\data" --save "%%~dp0%s\\save" %%*\n' % (title, win_up, win_up, bin_base, win_up, win_up))
    elif target == "macos":
        app = os.path.join(pk, bin_base + ".app", "Contents")
        os.makedirs(os.path.join(app, "MacOS"), exist_ok=True)
        os.makedirs(os.path.join(app, "Resources"), exist_ok=True)
        shutil.copy2(exe, os.path.join(app, "MacOS", bin_base))
        os.chmod(os.path.join(app, "MacOS", bin_base), 0o755)
        mac_up = "../../../../.." if lite else "../../../.."
        open(os.path.join(app, "MacOS", bin_base + "-launcher"), "w", newline="\n").write(
            '#!/bin/sh\n'
            '# Resolves shared output/data/ (or bundled data/) and stores saves in ~/Library/Application Support/%s/save.\n'
            'D="$(cd "$(dirname "$0")" && pwd)"\n'
            'S="$HOME/Library/Application Support/%s/save"\n'
            'mkdir -p "$S"\n'
            'if [ -f "$D/../Resources/data/menu.bin" ]; then DATA="$D/../Resources/data"\n'
            'elif [ -f "$D/%s/data/menu.bin" ]; then DATA="$D/%s/data"\n'
            'else DATA="$D/../Resources/data"; fi\n'
            'exec "$D/%s" "$DATA" --save "$S" "$@"\n' % (bin_base, bin_base, mac_up, mac_up, bin_base))
        os.chmod(os.path.join(app, "MacOS", bin_base + "-launcher"), 0o755)
        cmd = os.path.join(pk, "play.command")
        open(cmd, "w", newline="\n").write('#!/bin/sh\nexec "$(dirname "$0")/%s.app/Contents/MacOS/%s-launcher" "$@"\n' % (bin_base, bin_base))
        os.chmod(cmd, 0o755)
        open(os.path.join(app, "Info.plist"), "w", newline="\n").write(
            '<?xml version="1.0" encoding="UTF-8"?>\n'
            '<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">\n'
            '<plist version="1.0"><dict>\n'
            '  <key>CFBundleName</key><string>%s</string>\n'
            '  <key>CFBundleDisplayName</key><string>%s</string>\n'
            '  <key>CFBundleIdentifier</key><string>%s</string>\n'
            '  <key>CFBundleExecutable</key><string>%s-launcher</string>\n'
            '  <key>CFBundlePackageType</key><string>APPL</string>\n'
            '  <key>CFBundleVersion</key><string>1.8.0</string>\n'
            '  <key>CFBundleShortVersionString</key><string>1.8.0</string>\n'
            '  <key>NSHighResolutionCapable</key><true/>\n'
            '  <key>LSMinimumSystemVersion</key><string>10.13</string>\n'
            '</dict></plist>\n' % (title, title, "net.fura3dxplus.lite" if lite else "net.fura3dxplus.port", bin_base))
    else:
        shutil.copy2(exe, os.path.join(pk, bin_base))
        os.chmod(os.path.join(pk, bin_base), 0o755)
        p = os.path.join(pk, "play.sh")
        open(p, "w", newline="\n").write(
            '#!/bin/sh\n'
            'cd "$(dirname "$0")"\n'
            'mkdir -p %s/save\n'
            '[ -f %s/save/log.txt ] && mv -f %s/save/log.txt %s/save/log-prev.txt\n'
            './%s %s/data --save %s/save "$@" 2>&1 | tee %s/save/log.txt\n' % (rel_up, rel_up, rel_up, rel_up, bin_base, rel_up, rel_up, rel_up)
        )
        os.chmod(p, 0o755)
    open(os.path.join(pk, "README.txt"), "w", encoding="utf-8", newline="\n").write(
        "%s (%s build)\n"
        "Shared game data lives once at: %s/data/\n"
        "Shared saves live at:           %s/save/\n"
        "For personal use only: never share output/data/.\n" % (title, target, rel_up, rel_up))
    make_mods(OUTPUT_DIR)  # (one mods/ beside the one data/, for every edition and platform)
    say("staged %s%s build -> %s (uses shared %s)" % (target, " (lite)" if lite else "", pk, DATA_DIR))


# --------------------------------------------------------------------------------------------------------- doctor
def doctor():
    ok = True

    def line(name, found, hint):
        nonlocal ok
        say("  %-26s %s" % (name, found if found else "MISSING - " + hint))
        ok &= bool(found)

    say("python:", sys.version.split()[0], sys.executable)
    for m in ("capstone", "unicorn", "PIL", "numpy"):
        try:
            __import__(m)
            line("python module " + m, "ok", "")
        except ImportError:
            line("python module " + m, None, "pip install -r tools/requirements.txt")
    line("C++ demangler", which("c++filt", "llvm-cxxfilt") or ("built with Zig or a C++ compiler" if (find_zig() or which("g++", "clang++")) else None), "python build.py setup-zig (Windows) or apt install binutils")
    line("ffmpeg (for the sound/movies)", os.environ.get("FFMPEG") or which("ffmpeg"), "a full build with the Bink decoder: winget install Gyan.FFmpeg, apt install ffmpeg")
    say("compilers:")
    line("zig", find_zig(), "python build.py setup-zig")
    line("mingw-w64 gcc", which("x86_64-w64-mingw32-gcc-posix", "x86_64-w64-mingw32-gcc"), "MSYS2 (pacman -S mingw-w64-x86_64-gcc) or apt install gcc-mingw-w64-x86-64-posix")
    line("gcc / clang", which("gcc", "clang", "cc"), "apt install build-essential (macOS: xcode-select --install)")
    line("SDL2 for mingw", sdl2_mingw(), "python build.py setup-sdl2")
    line("SDL2 (Linux dev files)", which("sdl2-config") or (which("pkg-config") and subprocess.run([which("pkg-config"), "--exists", "sdl2"]).returncode == 0 and "pkg-config"), "apt install libsdl2-dev libegl1-mesa-dev libgles2-mesa-dev (macOS: brew install sdl2)")
    say("Windows needs one of (zig, mingw-w64) plus SDL2 for mingw; Linux needs gcc/clang plus the SDL2 dev files; macOS needs the Xcode "
        "command line tools plus SDL2 (`brew install sdl2`). The rest is for the data.")


def _has(mod):
    try:
        __import__(mod)
        return True
    except ImportError:
        return False


def pipeline(*args):
    run([sys.executable, os.path.join(ROOT, "tools", "pipeline.py")] + list(args), cwd=ROOT)


# -------------------------------------------------------------------------------------------------------- wizard
# The guided path for people who just want the game: `python build.py` (or double-click setup.bat / run ./setup.sh).
# It installs what it can by itself, asks where your copy of the game is, checks it, builds, and says where the result is.
from setupkit import KNOWN, identify, find_other, Bar, counting, run_logged, progress, TERMUX, DATA_WEIGHTS  # noqa: E402,F811  (the versions' main, the chosen copy checked; the progress bar)
KNOWN_MD5 = {v: k for k, v in KNOWN.items()}
REQ_MODULES = ["capstone", "unicorn", "PIL", "numpy"]


def ensure_modules():
    """the Python packages the converters use; installs them, in a private virtual environment if the system Python refuses"""
    missing = [m for m in REQ_MODULES if not _has(m)]
    if not missing:
        say("Python packages: all there.")
        return
    req = os.path.join(ROOT, "tools", "requirements.txt")
    say("Installing the Python packages the converters need (%s)..." % ", ".join(missing))
    if subprocess.run([sys.executable, "-m", "pip", "install", "-r", req]).returncode == 0:
        import importlib
        importlib.invalidate_caches()
        return
    if sys.prefix != getattr(sys, "base_prefix", sys.prefix):
        die("could not install the Python packages (pip failed, see above)")
    say("The system Python would not take them; making a private environment in .super3dx/venv ...")
    venv = os.path.join(TOOLS, "venv")
    if subprocess.run([sys.executable, "-m", "venv", venv]).returncode:
        die("could not make a virtual environment. On Debian/Ubuntu run: sudo apt install python3-venv python3-pip")
    # (the python.org Python's venv has Scripts\python.exe; MSYS2's, on Windows too, has bin/python.exe or bin/python3: take whichever is there)
    cands = [os.path.join(venv, d, n) for d in ("Scripts", "bin") for n in ("python.exe", "python3.exe", "python", "python3")]
    py = next((c for c in cands if os.path.isfile(c)), None)
    if not py:
        die("the virtual environment was made but has no Python in it (looked in %s). Install Python from python.org and run setup again, "
            "or run: %s -m pip install --break-system-packages -r %s" % (venv, sys.executable, req))
    if subprocess.run([py, "-m", "pip", "install", "-r", req]).returncode:
        die("could not install the Python packages (pip failed, see above)")
    sys.exit(subprocess.run([py] + sys.argv).returncode)  # carry on inside it


def ffmpeg_problem(path):
    """None if this ffmpeg runs and has the Bink video decoder the arcade's movies need, else what is wrong with it"""
    try:
        r = subprocess.run([path, "-hide_banner", "-decoders"], capture_output=True, text=True, timeout=60)
    except FileNotFoundError:
        return "the file does not exist or cannot be started"
    except (OSError, subprocess.SubprocessError) as e:
        return "it did not run (%s)" % e
    if r.returncode:
        return "it ran but failed (exit code %d)" % r.returncode
    if "bink" not in r.stdout.lower():
        return "it has no Bink decoder (a 'full' build is needed, not an 'essentials' one)"
    # the movies are made with libx264 (tools/pipeline.py): a build without it (an LGPL one, some package managers' own) passed the check above and
    # stopped the conversion at the movies step an hour in, "Unrecognized option 'preset'" (issue 106)
    try:
        e = subprocess.run([path, "-hide_banner", "-encoders"], capture_output=True, text=True, timeout=60)
    except (OSError, subprocess.SubprocessError) as ex:
        return "it did not run (%s)" % ex
    if "libx264" not in e.stdout:
        return "it has no libx264 encoder, which the movies need (a 'full' build has it)"
    return None


def find_ffmpeg():
    """the first ffmpeg that works: FFMPEG, the PATH, the setup's own copy, a winget install (not on this process's PATH yet if it was made in this session)"""
    cands = [os.environ.get("FFMPEG"), which("ffmpeg")]
    exe = "ffmpeg.exe" if os.name == "nt" else "ffmpeg"
    cands += glob.glob(os.path.join(TOOLS, "ffmpeg", "**", exe), recursive=True)
    if os.name == "nt":
        base = os.path.join(os.environ.get("LOCALAPPDATA", ""), "Microsoft", "WinGet")
        cands.append(os.path.join(base, "Links", "ffmpeg.exe"))
        cands += glob.glob(os.path.join(base, "Packages", "Gyan.FFmpeg*", "**", "bin", "ffmpeg.exe"), recursive=True)
    for c in cands:
        if not c:
            continue
        why = ffmpeg_problem(c)
        if not why:
            return c
        say("ffmpeg at %s will not do: %s" % (c, why))
    return None


# a pinned 'full' build (it has the Bink decoder), Gyan's own GitHub release: its SHA-256 as GitHub lists it for the asset
FFMPEG_ZIP = ("https://github.com/GyanD/codexffmpeg/releases/download/9.0.2/ffmpeg-9.0.2-full_build.zip",
              "759d0a9831c436a0eb331ad36f236c06cb04aaa0005da46571f0e9d3d9206f6b")


def setup_ffmpeg():
    """a portable ffmpeg (Windows), kept in .super3dx/ffmpeg: the pinned download, its SHA-256 checked. None if it could not be had"""
    if os.name != "nt":
        return None
    url, sha = FFMPEG_ZIP
    dest = os.path.join(TOOLS, os.path.basename(url))
    out = os.path.join(TOOLS, "ffmpeg")
    try:
        download(url, dest, sha)  # (stops the setup with its own message when it cannot)
    except SystemExit as e:
        say(str(e))
        return None
    try:
        shutil.rmtree(out, ignore_errors=True)
        zipfile.ZipFile(dest).extractall(out)
    except (zipfile.BadZipFile, OSError) as e:
        say("could not unpack it (%s)" % e)
        return None
    finally:
        try:
            os.remove(dest)
        except OSError:
            pass
    return find_ffmpeg()


def preflight():
    """problems that would only show up an hour into the build; returns a message, or None if all is well"""
    if sys.version_info < (3, 9):
        return "Python %d.%d is too old: Fura3DXPlus needs Python 3.9 or newer (https://www.python.org/downloads/)." % sys.version_info[:2]
    try:
        os.makedirs(TOOLS, exist_ok=True)
        probe = os.path.join(TOOLS, ".write-test")
        open(probe, "w").write("x")
        os.remove(probe)
    except OSError as e:
        return ("I cannot write to the project folder (%s).\n  Move the folder somewhere you can write, such as C:\\Fura3DXPlus or your home folder, "
                "not Program Files or a read-only location, and run setup again.\n  (%s)" % (ROOT, e))
    if os.name == "nt" and len(ROOT) > 70:
        return ("WARN:This folder's path is long (%d characters) and Windows can fail on very long paths during the build.\n  Moving the project folder "
                "closer to the drive's root, such as C:\\Fura3DXPlus, avoids that." % len(ROOT))
    try:
        ROOT.encode("ascii")
    except UnicodeEncodeError:
        return ("WARN:This folder's path has characters other than plain English letters and digits, which some of the build tools may not handle.\n"
                "  Moving the project folder to a simple path, such as C:\\Fura3DXPlus, avoids that.")
    return None

SKIP_HASH = ("tools/dev/", "tools/test/", "tools/pi/", "tools/setupkit.py", "tools/setup_", "tools/headline/dev/", "tools/headline/README.md", "tools/demangle.cpp",
             "tools/vkprogs/", "tools/vkglsl.py",  # (the Android app's Vulkan shader table: build_apk.py's, none of the data's)
             "tools/vs_server.py",  # (the stand-alone versus server)
             "tools/cardimport.py",  # (the YACardEmu card import: writes saves, no data)
             "tools/modkit.py",  # (the game folder's mods/ and its templates: none of the data)
             "tools/perf_summary.py",  # (reads players' perf logs)
             "tools/mini.py", "tools/leftovers.py", "tools/edition_ribbon.py",  # (Mini's smaller copy of the data, the packages' check, the icon: none of the conversion's)
             "tools/updater.py", "tools/release_notes.py",  # (build.py update, a GitHub release's text)
             "tools/uifont.py",  # (writes src/uifont.h, which is in git: none of the data)
             "tools/fonts/", "tools/par.py")  # (the fonts used only where the system has none, Termux's; the process pool, which changes no output)


def _generated_in_tools(rel):
    """files the generators write into tools/ (they are git-ignored): not part of what makes the data"""
    d, f = os.path.split(rel)
    if d == "tools":
        return (f.endswith(".json") and f != "jpids.json") or f.endswith("_texts.txt") or f == "uvtab.txt"
    return rel == "tools/stage/barricades.txt" or rel.startswith("tools/vsdisc/")


def tools_hash(skip=(), only=None):
    """a fingerprint of everything that decides what the converted data and the generated sources look like: the converters and generators
    (not the setup helpers, tests and Pi scripts). If it is unchanged since a build, that build's data is still valid. skip: files left out
    (core_hash); only: just these files (step_hash)."""
    h = hashlib.sha256()
    base = os.path.join(ROOT, "tools")
    for dp, dn, fn in os.walk(base):
        dn[:] = sorted(d for d in dn if d != "__pycache__")
        for f in sorted(fn):
            full = os.path.join(dp, f)
            rel = os.path.relpath(full, ROOT).replace(os.sep, "/")
            if f.endswith(".pyc") or rel.startswith(SKIP_HASH) or _generated_in_tools(rel) or rel in skip or (only is not None and rel not in only):
                continue
            h.update(rel.encode())
            h.update(open(full, "rb").read().replace(b"\r\n", b"\n"))
    return h.hexdigest()


# Conversion steps cheap enough to redo alone (tools/pipeline.py convert --only <step>, seconds): the tools files only that step reads, and the data
# files it writes. When nothing but these files changed since a build, the setup redoes those steps and copies their files into the build, instead of the
# hour-long conversion. (A file another step reads too belongs to the core: changing it still converts everything.)
STEP_ONLY = {"extras": (("tools/extrapack.py", "tools/pack_fura_discs.py"), ("menu_extra.bin",)),
             "sound": (("tools/soundlist.py",), ("sound",)),  # (a folder: copied whole, the music in it kept)
             "hud": (("tools/hudpack.py",), ("hud.bin", "meters.bin")),  # (the race HUD and the cars' dials: the Japan build's R35 needles, issue 121)
             "menu-music": (("tools/menubgm.py",), ("sound",)),  # (Maxi 3's and 3DX's menu music, issue 94)
             "ghosts": (("tools/ghostpack.py",), ("ghosts.bin",)),  # (the starter ghosts of Ghost Versus Battle)
             "coin": (("tools/stage/pack_coin.py",), ("coin.wpk", "tgfloor.wpk")),  # (the Maxi Coin of its result screen, the floor grid of the ghost battle's cars coming in)
             "minicourse": (("tools/stage/pack_mini.py",), ("minicourse.wpk", "minicourse.names"))}
# the maps (seconds each): no files of their own (pack.py and pack_city.py are every pack's), so only an UPGRADES entry names them
STEP_ONLY.update({"tokyo-day": ((), ("tokyo.wpk", "sky.wpk")), "tokyo-night": ((), ("tokyo_night.wpk", "sky_night.wpk"))})
# (a map's step packs its sky too: sky[_<city>][_night].wpk, every one at 8 bits a channel since 1.1.2)
STEP_ONLY.update({"%s-%s" % (c, t): ((), tuple(f % (c, "" if t == "daytime" else "_night") for f in ("%s%s.wpk", "sky_%s%s.wpk")))
                  for c in ("oosaka", "hakone", "nagoya", "fukuoka") for t in ("daytime", "night")})
MAP_STEPS = tuple(s for s in STEP_ONLY if s.startswith(("tokyo-", "oosaka-", "hakone-", "nagoya-", "fukuoka-")))
# the car packs (a minute or two each): every step pack_cars.py makes, all redone when it changes. The cars and the aero sets share data/cars
# (copied once, with the first)
STEP_ONLY.update({"cars": (("tools/stage/pack_cars.py",), ("cars",)), "cars-aero-a": (("tools/stage/pack_cars.py",), ()),
                  "cars-aero-b": (("tools/stage/pack_cars.py",), ()), "cars-aero-c": (("tools/stage/pack_cars.py",), ()),
                  "wheels": (("tools/stage/pack_cars.py",), ("wheels",)), "characters": (("tools/stage/pack_cars.py",), ("chara",))})
CAR_STEPS = ("cars", "cars-aero-a", "cars-aero-b", "cars-aero-c", "wheels", "characters")
# the stickers (pack_vinyl.py: a few minutes, every car's)
STEP_ONLY["vinyl"] = (("tools/stage/pack_vinyl.py",), ("vinyl",))
# the attract intro (tools/introsrc.py: a Gemballa build's is the Japan dump's, with the Blackbird, issue 181)
STEP_ONLY["intro"] = (("tools/introsrc.py",), ("intro.mp4", "intro.wmv"))
# the Export version's Gemballa cars from a Japan dump (tools/gemballa.py, issue 79), put in or taken out of an existing build: the generation (every
# update's), their car packs, aero A (they have no B or C), the story's rival models, their stickers, menu_extra.bin (their pictures, names and the
# six-maker select) and the intro (the Blackbird's). menu.bin is the same with or without them: no hour-long conversion either way.
GEM_STEPS = ("cars", "cars-aero-a", "characters", "vinyl", "extras", "intro")
# steps whose files the sources' generation makes (pipeline.py gen, which every update runs first): only copied, no conversion step run
GEN_STEPS = ("minicourse",)
_STEP_FILES = tuple(f for files, _ in STEP_ONLY.values() for f in files)


def core_hash():
    """tools_hash without the files of STEP_ONLY's steps"""
    return tools_hash(skip=_STEP_FILES)


def step_hash(name):
    return tools_hash(only=STEP_ONLY[name][0])


# Builds made before build-info.json had "core" and "steps": their "tools" fingerprint, the core fingerprint the tools had then, and the steps that bring
# that build's data up to date. An entry counts only while the core is still that one (anything else changed since: the full conversion, as before).
CORE_NOW = "d3c25de8fb980d45971ab0a448ef1cdf996d9734ff990aa6614e876d956bf67a"  # (core_hash() of these tools: once any core file changes it no longer matches, and the upgrades below give way to the full conversion)
# The next release (after 1.2.4, Dec 2026): CORE_NOW is left as it was on purpose. core_hash() is another now (meterdb.py, extrapack.py and
# cardb.py changed: the turbo gauge, the ghost battle's pictures, the arcade's maker numbers), so neither CORE_SAME nor UPGRADES applies and every
# earlier build's data is converted whole: meters.bin and menu_extra.bin come out new, with no half-updated data to go wrong. After that release,
# set CORE_NOW to its core_hash() as usual.
# Cores from before whose data differs from today's only by STEP_ONLY's steps: a build-info.json with "steps" says which of them it lacks.
CORE_SAME = (
    "058ac4e106618bde6558cee82cc7821727069fcd2ca0f5ffe59a36170c5cd3d7",  # 1.2.0 to 1.2.3: since then the menu-music step (pipeline.py: the step alone, issue 94), hudpack.py the hud step's own and 12 ids more in jpids.json (the code's, issue 121)
    "9811df7521cce8937b48cea4c2275c1f2a582ebcbdd4bc7d82b0e3e0144f2711",  # between 1.2.3 and 1.2.4 (never released): with the menu-music step, before issue 121
    "9792fe985d6615f9cb77e71f53b0da8363e2003b347592f6725b019a81beba65",  # 1.2.4: since then Ghost Versus Battle (the ghosts step, extras' pictures and card pages) and the story rivals' cars (extras' names; cardb.py, rivaldb.py, ghostdb.py, gemballa.py, pack_backfire.py: generated sources, which every update makes anew)
    "48f6d1859c877756e36b1db2112d4c8b256bc2aac786022e752624c53eaf7338",  # before time attack's recorded runs: tools/addrs/export.json's three addresses more (the sampler's, for rc_addr.h, which every update makes anew); the data the same
)
# The same for a core newer than CORE_NOW (CORE_NOW's entries above stay as they are: changing it would bring back the old builds' upgrades):
# a build-info.json whose core is one of CORE_SAME_TODAY's keeps its data while the tools' core is CORE_TODAY.
CORE_TODAY = "d92babcf9dbc57f1472ca42cff4aa9afa20586545e65e5d309fb803c727d37a7"  # (core_hash() of these tools; tools/test/check_core.py says when it is stale)
CORE_SAME_TODAY = (  # (Fura's own: upstream's hashes do not apply, its tools differ)
    "e24541e0e355f322026f886fce85fda3f8b3bc822a89a861ca9c0344bf9c7f96",  # v1.3.6: since then upstream 1.3.2's gull wing doors (scene.py, pack.py, jpids.json, weartexts.py: what the cars and extras steps read; upstream compared every other data file byte for byte), so only those steps are redone
    "0ef714ebfc245a8f8ca0fa6e6c46e47cdabbed7682657b0596a0b4fa151e2bf4",  # v1.4.0, v1.4.1: the same tools and mini.py, leftovers.py, edition_ribbon.py, which make no data
    "26cf0921706271354d0cc03e5ca1724a94502173d4236133da466cd08b861129",  # v1.4.2, v1.5.0: since then upstream 1.3.3 (cardb.py: the story cars' shown names, in cardb.h; pipeline.py: a dump view refused, the intro a step of its own, which every older build lacks and so makes again), mkrcfn.py (two names more in rc_fn.h, which every update makes anew), ghostpace.py (makes no data)
    "525cefd48b867f89f10fe78d7f28c57434cdc534f89f05088fddd1c44970b99d",  # v1.5.1: since then the DLC Kit removed and a comment in pack_custom_map.py, which make no data
    "8e4382c2611568a2a9eac42c5e56a047eb9757c9db5af91e2a9f3874e433a638",  # v1.5.2 to v1.6.2: since then mkrcfn.py's longer list (rc_fn.h, which every build makes anew) and updater.py left out, which make no data
    "d8ac46a704ca4fe37a61468307cee71e0e7177fbdc5f7de62d50619bef46acba",  # v1.7.0, v1.7.1: since then updater.py left out
)
# Step fingerprints whose output is the same as today's step's (compared byte for byte): a build made with them does not redo the step
STEP_SAME = {}  # (1.3.0's car packs differ from today's: today's have the black name plates)
STEP_SAME.update({"vinyl": ("822675e040a8d1c2900eb692f154a71159f3f9609c91e4bd928c6157aaebde34",)})  # 1.3.0's pack_vinyl.py (likewise)
UPGRADES = {
    # Every entry's core is today's: tools/stage/pack_cars.py became the car steps' own and the Android shader table (tools/vkprogs, vkglsl.py) left
    # the fingerprint after 1.1.2; nothing else in the core changed since 1.1.0. Since 1.1.2: the brake lamps' winkers by their meshes' names (issue
    # 89), so the car steps in every entry. Also since 1.1.2, the Export version's Gemballa cars (issue 79: cardb.py, menupack.py, pipeline.py, the new
    # gemballa.py): without them a build's data is the same as before (menu.bin the same file), only the generation every update runs changed. And
    # since 1.1.2 the night maps' flare models in a group of their own (pack.py --flare, pack_city.py, pipeline.py's Tokyo: the fake bloom, issue 70),
    # so the map steps in every entry. And since 1.1.2 menu_extra.bin's new pictures (TO BE CONTINUED, the Japan build's win streak, the
    # Gemballa additions, the three new course cards' names and pictures) and the course select's 3D maps of those three courses (issue 73:
    # pack_mini.py): extras and minicourse in every entry.
    # 1.1.0 (1ba50ff): since then extrapack.py's new top bar title (GAMEPLAY), and the sound step's own list (tools/soundlist.py: the hits and the brakes,
    # issue 70; pipeline.py's prepare_sound reads it, nothing else in the pipeline changed), pack_mini.py's story cards (the story select's map) and the
    # maps' buildings by the arcade's blocks (pack.py --blocks, given only by the map steps: every other pack is as it was)
    "130b88ea6bd87ed21dd9497ec3a697da35efbdfab66c80c38e3e9935f6979136": (CORE_NOW, ("extras", "ghosts", "coin", "hud", "sound", "menu-music", "minicourse") + MAP_STEPS + CAR_STEPS),
    # 1.1.1 (234418a): the sound step's list, the story's miniatures and the maps' blocks since; in both, every sky at 8 bits a channel
    # (pack.py --rgba8, given only by the skies: the map steps, which copy the sky packs too)
    "b96d2955f3aaf0c4c93bab30461d8285c174732884bd1077f0d94202d7e30124": (CORE_NOW, ("extras", "ghosts", "coin", "hud", "sound", "menu-music", "minicourse") + MAP_STEPS + CAR_STEPS),
    # 1.1.2 (de23fc2), and 1.1.2 as re-tagged (04a720b: the Android shader table's new programs, which made it a different fingerprint)
    "05dd1ac763c2f5935765a6c345c19abc1965470bd00831f96c1e395f15504bbf": (CORE_NOW, ("extras", "ghosts", "coin", "hud", "sound", "menu-music", "minicourse") + MAP_STEPS + CAR_STEPS),
    "c07c3430271184cc95cf295c9f0ad2c48c0df93f94924488c907919289f7d4eb": (CORE_NOW, ("extras", "ghosts", "coin", "hud", "sound", "menu-music", "minicourse") + MAP_STEPS + CAR_STEPS),
}


def steps_to_redo(info):
    """the STEP_ONLY steps that bring a build's data up to date ([] none: it is), or None when the whole conversion is needed"""
    if not info:
        return None
    if info.get("tools") == tools_hash():
        return []
    core = core_hash()
    if (info.get("core") == core or (core == CORE_NOW and info.get("core") in CORE_SAME) or
            (core == CORE_TODAY and info.get("core") in CORE_SAME_TODAY)) and isinstance(info.get("steps"), dict):
        return [s for s in STEP_ONLY if info["steps"].get(s) != step_hash(s) and info["steps"].get(s) not in STEP_SAME.get(s, ())]
    up = UPGRADES.get(info.get("tools"))
    if up and up[0] == core:
        return list(up[1])
    return None


def read_info(folder):
    try:
        import json
        return json.load(open(os.path.join(folder, "build-info.json"), encoding="utf-8"))
    except (OSError, ValueError):
        return None


def gemballa_of(info):
    """the Japan dump an earlier build's Gemballa cars came from (build-info.json), or None"""
    g = (info or {}).get("gemballa")
    return g.get("dir") if isinstance(g, dict) else None


def write_info(folder, md5, region, game=None):
    import json, time
    jp = os.environ.get("SUPER3DX_GEMBALLA")
    commit = None
    if which("git") and os.path.isdir(os.path.join(ROOT, ".git")):
        r = subprocess.run(["git", "rev-parse", "--short", "HEAD"], cwd=ROOT, capture_output=True, text=True)
        commit = r.stdout.strip() or None
    json.dump({"tools": tools_hash(), "core": core_hash(), "steps": {s: step_hash(s) for s in STEP_ONLY}, "main_md5": md5, "region": region, "built": time.strftime("%Y-%m-%d %H:%M"), "source_commit": commit, "game_dir": game,
               "gemballa": {"dir": jp, "main_md5": gemballa.JAPAN_MD5} if jp else None},
              open(os.path.join(folder, "build-info.json"), "w", encoding="utf-8"), indent=1)


def _get_json(url):
    """the JSON at a URL (the GitHub API), or None; Python's own HTTPS first, then the system's downloader (see _fetch_with_system_tool)"""
    import json, tempfile
    req = urllib.request.Request(url, headers={"User-Agent": "Fura3DXPlus-setup", "Accept": "application/vnd.github+json"})
    try:
        with urllib.request.urlopen(req, timeout=20) as r:
            return json.loads(r.read().decode("utf-8"))
    except (OSError, ValueError):
        pass
    part = os.path.join(tempfile.gettempdir(), "fura3dxplus-api.json")
    try:
        if _fetch_with_system_tool(url, part):
            return json.load(open(part, encoding="utf-8"))
    except (OSError, ValueError):
        pass
    return None


def _soft_download(url, dest):
    """a download that reports failure instead of stopping the setup"""
    say("downloading", url)
    part = dest + ".part"
    try:
        with urllib.request.urlopen(url, timeout=120) as r, open(part, "wb") as f:
            copy_with_bar(r, f, os.path.basename(dest))
        os.replace(part, dest)
        return True
    except OSError:
        pass
    if _fetch_with_system_tool(url, part):
        os.replace(part, dest)
        return True
    return False


def self_update():
    """look for a newer version on GitHub and offer to install it (tools/updater.py), then run the new one"""
    import updater
    r = updater.check(ROOT, say, yes, which, _get_json, _soft_download)
    if r == "updated":
        say("\nThe setup itself was updated: starting the new one.\n")
        env = dict(os.environ, SUPER3DX_NO_UPDATE="1")  # (no second check)
        sys.exit(subprocess.call([sys.executable, os.path.abspath(__file__)] + sys.argv[1:], env=env))
    return r


def last_game():
    """the game folder an earlier build here was made from (build-info.json), if it is still there: the newest of them"""
    found = []
    candidates = [os.path.join(DATA_DIR, "build-info.json")]
    for pat in ("Fura3DXPlus-*", "Super3DXPlus-*"):
        candidates += glob.glob(os.path.join(ROOT, pat, "build-info.json"))
    for f in candidates:
        if not os.path.isfile(f):
            continue
        info = read_info(os.path.dirname(f))
        g = info and info.get("game_dir")
        if g and os.path.isdir(g) and find_game(g):
            found.append((info.get("built", ""), g))
    return [g for _, g in sorted(found, reverse=True)]


def refresh(game, target, opt, jobs, steps=()):
    """the quick update: the generated sources and the player; no data conversion but the quick steps asked for (STEP_ONLY: steps)"""
    pipeline("gen", game, "--phys")
    for s in steps:
        if s not in STEP_ONLY:
            die("not a quick step: %s" % s)
        if s not in GEN_STEPS:  # (the generation above made those)
            pipeline("convert", game, "--only", s)
    build_exe(target, None, opt, jobs)


def _rmtree(path):
    """a folder off, read-only files too (Windows will not delete those, and a copy from a read-only dump or OneDrive leaves them); what still
    will not come off is left"""
    import stat

    def again(fn, p, _exc):
        try:
            os.chmod(p, stat.S_IWRITE)
            fn(p)
        except OSError:
            pass
    if os.path.isdir(path):
        if sys.version_info >= (3, 12):
            shutil.rmtree(path, onexc=again)
        else:
            shutil.rmtree(path, onerror=again)


def seed_work_data(data, redo):
    """before an update's quick steps: the work folder (output/data/, which the last full conversion left, maybe the other version's) given this build's own
    menu.bin, which extrapack.py checks its pictures against, and its own copies of what the steps write (a folder like sound/ is copied back whole).
    With the Export version's there, a Japan update left out the Japan pictures the Export menu.bin has (issue 155)."""
    work = DATA_DIR
    os.makedirs(work, exist_ok=True)
    names = {"menu.bin"} | {f for s in redo for f in STEP_ONLY[s][1]}
    for f in sorted(names):
        src, dst = os.path.join(data, f), os.path.join(work, f)
        if os.path.isdir(src):
            _rmtree(dst)
            shutil.copytree(src, dst, dirs_exist_ok=True)  # (what would not come off, a file OneDrive holds say, is written over: issue 179)
        elif os.path.isfile(src):
            if os.path.isfile(dst):
                import stat
                os.chmod(dst, stat.S_IWRITE)  # (a read-only one is not written over on Windows)
            shutil.copy2(src, dst)


def drop_gemballa(data):
    """the Gemballa cars' packs out of an Export build's data folder (tools/pipeline.py drop_gemballa)"""
    import pipeline as pl
    return pl.drop_gemballa(data)


def _pick(prompt, skip=None):
    """a game folder the player chooses (browsed, pasted or dragged in): find_game's folder, "skip" (when skip names what s does), or None to quit"""
    empty = 0
    while True:
        say("\n" + prompt)
        say(("Type or paste the folder's path (for example /sdcard/Download/WMMT3DX) and press Enter." if TERMUX else
             "Press Enter to browse for it, or paste / drag the folder into this window and press Enter.") +
            ("\n" + skip if skip else "") + "  (q to quit)")
        a = ask("> ")
        if a.lower() == "q":
            return None
        if skip and a.lower() in ("s", "skip", "n", "no"):
            return "skip"
        f = a or browse_folder()
        if not f:
            empty += 1
            if skip and empty >= 2:  # (nothing chosen twice, or no one at the keyboard)
                return "skip"
            if empty >= 5:
                return None
            continue
        g = game_from(f)
        if g:
            return g
        say("\nNo `main` file and `data` folder found in: %s" % f)


def _check(game):
    """(md5, version) of a chosen game folder after saying what it is, or None after saying why it will not do"""
    md5, main_v, data_v, problem = identify(game)
    say("\nGame folder: " + game)
    if problem:
        say("This copy will not work: " + problem)
        return None
    if main_v:
        say("Recognised: the %s version of 3DX+%s." % (main_v, " (Japanese text, with the three Gemballa cars)" if main_v == "Japan" else
                                                       " (English text, without the three Gemballa cars)"))
        return md5, main_v
    say("Its `main` is not one of the versions this project was tested with (its MD5 is %s; the Japan version's is %s, the Export\n"
        "version's %s: docs/BUILDS.md). A different revision or a damaged copy. It may still work, but expect problems." %
        (md5, *sorted(KNOWN, key=lambda k: KNOWN[k] != "Japan")))
    if not yes("Carry on anyway?", False):
        return None
    return md5, "Custom"


def choose_game(folder=None, gem_arg=None, also=()):
    """Step 2 of the setup: the copy of the game to build from, and for the Export version the Japan copy its Gemballa cars come from.
    Either version may be chosen first: the setup says what it found and offers the other (found by itself beside it when it can).
    `also`: more folders to look for the other version in (the phone's setup: every game folder it found). Returns (game, md5, version,
    japan_dump or None), or None to stop."""
    if not folder:  # (one already chosen, from a list or the command line: no need to explain the choice)
        say("Choose your copy of the game: the folder with a file called `main` and a folder called `data` inside.")
        say("Either version works: Japan (Japanese text) or Export (English). If you have both, choose either one first and the setup")
        say("will offer to combine them into the English version with the Gemballa cars.")
    game = game_from(folder) if folder else None
    if folder and not game:
        say("\nNo `main` file and `data` folder found in: %s" % folder)
    if not game and not folder:
        for g in last_game()[:1]:
            say("\nYour last build here used this game folder:\n    " + g)
            if yes("Use it again?"):
                game = find_game(g)
    while True:
        if not game:
            game = _pick("Choose your game folder.")
            if not game:
                return None
        ok = _check(game)
        if ok:
            break
        game = None
    md5, region = ok
    if region == "Japan":
        if gem_arg and gem_arg.lower() != "none":
            die("--gemballa is for the Export version: choose the Export version's folder as the game")
        if gem_arg:
            return game, md5, region, None
        other = find_other(game, "Export", list(also) + last_game())
        say("\nWith the Export version too, the setup can make the English version with the Gemballa cars added from this one.")
        if other:
            say("I found your Export version here:\n    " + other)
            if yes("Build the English version with the Gemballa cars from the two? (n: the Japan version)"):
                return _export_with(other, game)
            return game, md5, region, None
        say("  1) build the Japan version (Japanese text)")
        say("  2) choose your Export version too, for the English version with the Gemballa cars")
        if ask("Which? [1] ", "1").strip() != "2":
            return game, md5, region, None
        while True:
            ex = _pick("Choose your Export version's folder.", "To build the Japan version instead, type s and press Enter.")
            if not ex:
                return None
            if ex == "skip":
                return game, md5, region, None
            r = _check(ex)
            if r and r[1] == "Export":
                return _export_with(ex, game)
            if r:
                say("That is the %s version, not the Export version." % r[1])
    if region != "Export":
        return game, md5, region, None
    # the Export version: the Gemballa cars from a Japan copy (issue 79)
    if gem_arg:
        if gem_arg.lower() == "none":
            return game, md5, region, None
        why = gemballa.problem(gem_arg)
        if why:
            die("--gemballa: " + why)
        return game, md5, region, gemballa.find_dump(gem_arg)
    say("\nThe Export version comes without the three Gemballa cars (and its story gives their drivers other cars). With your Japan")
    say("version too, the setup puts them back: the cars in the car select and the story's Gemballa rivals. Everything else stays English.")
    old = gemballa_of(read_info(os.path.join(ROOT, "Fura3DXPlus-Export")))
    near = (gemballa.find_dump(old) if old and not gemballa.problem(old) else None) or find_other(game, "Japan", list(also) + last_game())
    if near:
        say("%s:\n    %s" % ("Your last build had them, from the Japan version in" if old and near == gemballa.find_dump(old) else
                              "I found your Japan version here", near))
        if yes("Add the Gemballa cars from it?"):
            return game, md5, region, near
        return game, md5, region, None
    while True:
        jp = _pick("To add the Gemballa cars, choose your Japan version's folder.",
                   "Without a Japan version (or to build without them), type s and press Enter.")
        if not jp:
            return None
        if jp == "skip":
            say("The Export version, without the Gemballa cars.")
            return game, md5, region, None
        why = gemballa.problem(jp)
        if not why:
            say("The Gemballa cars come from: " + gemballa.find_dump(jp))
            return game, md5, region, gemballa.find_dump(jp)
        say("\nThat folder will not do: " + why)


def _export_with(export, japan):
    """the English version with the Gemballa cars: the Export copy built, the Japan copy giving the cars"""
    md5 = KNOWN_MD5["Export"]
    why = gemballa.problem(japan)
    if why:
        say("\nThe Gemballa cars cannot come from the Japan copy: " + why + "\nBuilding the Export version without them.")
        return export, md5, "Export", None
    say("\nBuilding the Export version (English) from:\n    %s\nwith the Gemballa cars from the Japan version in:\n    %s" % (export, japan))
    return export, md5, "Export", gemballa.find_dump(japan)


def move_aside(dest):
    """rename a game folder out of the way of its new build: the path it went to, or None while something holds it (Windows will not move a folder a running game,
    an Explorer window or a command window has open, issue 97). A leftover .old that could not be deleted gets a new name beside it, not a failed move onto it."""
    for i in range(1, 100):
        old = dest + (".old" if i == 1 else ".old%d" % i)
        shutil.rmtree(old, ignore_errors=True)
        if os.path.exists(old):
            continue
        try:
            os.replace(dest, old)
            return old
        except OSError:
            return None
    return None


def folder_movable(dest):
    """whether a game folder can be moved now (renamed and put straight back)"""
    import time
    tmp = dest + ".check"
    if os.path.exists(tmp):
        return False
    try:
        os.replace(dest, tmp)
    except OSError:
        return False
    for _ in range(50):
        try:
            os.replace(tmp, dest)
            return True
        except OSError:
            time.sleep(0.1)
    sys.exit("The game folder was moved to %s for a moment and could not be put back: rename it back to %s by hand." % (tmp, dest))


def wizard(folder, opt, jobs, full=False, gem_arg=None):
    target = "windows" if os.name == "nt" else "macos" if platform.system() == "Darwin" else "linux"
    total = 4
    for stream in (sys.stdout, sys.stderr):  # a Windows console that cannot show a character must not stop the build
        try:
            stream.reconfigure(errors="replace")
        except Exception:
            pass
    # Standalone fork: skip upstream auto-overwrite during guided setup (use `git fetch upstream` manually).
    problem = preflight()
    if problem and problem.startswith("WARN:"):
        say("\nNote: " + problem[5:])
        if not yes("Carry on anyway?", False):
            return 1
    elif problem:
        say("\nCannot start: " + problem)
        return 1
    say("")
    say("Fura3DXPlus setup")
    say("This builds the game from YOUR OWN copy of Wangan Midnight Maximum Tune 3DX+. It needs an internet connection for a few small")
    say("downloads and about 15 GB of free disk space. The build takes 5 to 20 minutes on most PCs; you can leave it alone while it works.")
    free = shutil.disk_usage(ROOT).free / 2**30
    if free < 15:
        say("\nWARNING: only %.0f GB free on this drive; the build needs about 15 GB." % free)
        if not yes("Carry on anyway?", False):
            return 1

    # 1 ------------------------------------------------------------------------------------------------------------
    step(1, total, "get the tools (automatic)")
    ensure_modules()
    if target == "windows":
        if not (find_zig() or which("x86_64-w64-mingw32-gcc-posix", "x86_64-w64-mingw32-gcc")):
            setup_zig()
        else:
            say("C compiler: found.")
        if not sdl2_mingw():
            setup_sdl2()
        else:
            say("SDL2: found.")
    else:
        missing = []
        if target == "macos" and which("xcode-select") and subprocess.run([which("xcode-select"), "-p"], capture_output=True).returncode != 0:
            missing.append("the Xcode command line tools")  # (/usr/bin/clang is a stub until they are installed)
        if not which("gcc", "clang", "cc"):
            missing.append("a C compiler")
        if not (which("sdl2-config") or (which("pkg-config") and subprocess.run([which("pkg-config"), "--exists", "sdl2"]).returncode == 0)):
            missing.append("the SDL2 development files")
        if missing:
            say("\nMissing: " + " and ".join(missing) + ". " + ("On macOS: the Xcode command line tools bring the compiler, Homebrew the rest:\n\n    xcode-select --install\n    brew install sdl2 ffmpeg\n"
                if target == "macos" else "On Ubuntu/Debian/Raspberry Pi OS, install them with:\n\n    sudo apt install build-essential libsdl2-dev libegl1-mesa-dev libgles2-mesa-dev ffmpeg\n"))
            say("then run this again.")
            return 1
    ff = find_ffmpeg()
    if not ff and os.name == "nt":
        say("\nffmpeg (it converts the game's sound and movies) is not installed, or the one on this PC will not do.")
        if which("winget") and yes("Install it now with winget? (a normal Windows installer; it may ask for permission)"):
            subprocess.run(["winget", "install", "--id", "Gyan.FFmpeg", "-e", "--accept-package-agreements", "--accept-source-agreements"])
            ff = find_ffmpeg()
        if not ff and yes("Download a portable copy for the setup to use instead? (about 200 MB, kept in the setup's own folder, nothing is installed)"):
            ff = setup_ffmpeg()
    if not ff:
        say("\nffmpeg is missing. Install it (Windows: winget install Gyan.FFmpeg, or https://www.gyan.dev/ffmpeg/builds/ - the 'full' build;")
        say("Linux: sudo apt install ffmpeg), then run this again.")
        return 1
    os.environ["FFMPEG"] = ff
    say("ffmpeg: " + ff)

    # 2 ------------------------------------------------------------------------------------------------------------
    step(2, total, "choose your game")
    picked = choose_game(folder, gem_arg)
    if not picked:
        return 1
    game, md5, region, jp = picked

    # 3 ------------------------------------------------------------------------------------------------------------
    import time
    dest = os.path.join(ROOT, "Fura3DXPlus-" + region)
    info = read_info(dest)
    exe_name = "Fura3DXPlus.exe" if target == "windows" else "Fura3DXPlus"
    if jp:
        os.environ["SUPER3DX_GEMBALLA"] = jp
    else:
        os.environ.pop("SUPER3DX_GEMBALLA", None)
    redo = steps_to_redo(info) if not full and info and info.get("main_md5") == md5 else None  # (the quick conversion steps the data needs: [] none, None all)
    gem_change = redo is not None and bool(jp) != bool(gemballa_of(info))
    if gem_change:  # (the Gemballa cars in or out of an existing build: its quick steps, whatever else it needs)
        redo = [s for s in STEP_ONLY if s in redo or s in GEM_STEPS]
    can_update = redo is not None and os.path.isfile(os.path.join(dest, exe_name)) and os.path.isdir(os.path.join(dest, "data"))
    if can_update:
        say("\nFound your earlier build: " + dest)
        built_when = (info.get("built", "earlier"), (" from commit " + info["source_commit"]) if info.get("source_commit") else "")
        if gem_change:
            say("Built %s%s. The Gemballa cars are %s it with a few of its files (%s), made again with the player:" %
                (built_when + ("put into" if jp else "taken out of", ", ".join(f for s in redo for f in STEP_ONLY[s][1]))))
            say("a few minutes, not the full conversion, and your saves are not touched (a Gemballa car in them stays there, unseen, "
                "until a build with them reads it again).")
        elif redo:
            say("Built %s%s. Most of its converted data is still valid; only a few small files (%s) are made again, with the player:" %
                (built_when + (", ".join(f for s in redo for f in STEP_ONLY[s][1]),)))
            say("a few minutes, not the full conversion, and your saves are not touched.")
        else:
            say("Built %s%s. The converted data is still valid (nothing that makes it has changed), so only the player needs rebuilding:" % built_when)
            say("a few minutes, and your saves and data are not touched.")
        if not yes("Update it now?"):
            return 1
    else:
        if os.path.isdir(dest):
            say("\nFound an earlier build in " + dest)
            say("It cannot be updated in place (%s), so the data must be converted again (5 to 20 minutes)." %
                ("you asked for a full rebuild" if full else "the data tools changed since, or it was built by an older setup"))
            say("Your saves in its `save` folder are kept: they are copied into the new build.")
        # the other version's saves, for a first build of this one (Japan to English, the common case): copied in at the end, that build keeping its own
        other_name = "Fura3DXPlus-" + ("Japan" if region == "Export" else "Export")
        other_save = os.path.join(ROOT, other_name, "save")
        bring_saves = None
        if not os.path.isdir(os.path.join(dest, "save")) and os.path.isdir(other_save) and os.listdir(other_save):
            say("\nYou have a %s build with saves (%s)." % ("Japan" if region == "Export" else "Export", os.path.join(other_name, "save")))
            if yes("Copy its saves into this %s build? (The %s build keeps its own; your cars, records and settings carry over.)" %
                   (region, "Japan" if region == "Export" else "Export")):
                bring_saves = other_save
        if not yes("\nReady. Start the build now? (5 to 20 minutes; nothing to click once it starts)"):
            return 1
        while os.path.isdir(dest) and not folder_movable(dest):  # (found now, not after the hour: the new build replaces this folder at the end; issue 97)
            say("\nThe earlier build in\n\n    %s\n\nis in use, so the new one could not replace it at the end. "
                "Close the game, any File Explorer window showing that folder, and any command window opened in it." % dest)
            if not yes("Check again?"):
                return 1
    step(3, total, "build the player" if can_update else "convert the data and build the game (nothing to click)")
    t0 = time.time()
    log = os.path.join(ROOT, "build", "logs", "setup-%s.txt" % time.strftime("%Y%m%d-%H%M%S"))
    say("(everything below is also saved in %s)\n" % os.path.relpath(log, ROOT))
    cmd = [sys.executable, os.path.abspath(__file__), "refresh" if can_update else "all", game, "--target", target, "-O" + opt, "-j", str(jobs)]
    if can_update and redo:
        cmd += ["--steps", ",".join(redo)]
        seed_work_data(os.path.join(dest, "data"), redo)
    try:
        rc = run_logged(cmd, log, None if can_update else DATA_WEIGHTS, "building")
    except KeyboardInterrupt:
        say("\nStopped. Nothing is broken: run setup again whenever you like.")
        return 1
    if rc:
        explain_failure(log, rc)
        return 1

    # 4 ------------------------------------------------------------------------------------------------------------
    step(4, total, "done")
    built = os.path.join(ROOT, "build", target)
    if can_update:
        try:
            for f in ([exe_name, "SDL2.dll"] + ANGLE_DLLS if target == "windows" else [exe_name]):
                shutil.copy2(os.path.join(built, f), os.path.join(dest, f))
            for s in redo:  # (the data files the quick steps made again, into the build's data folder)
                for f in STEP_ONLY[s][1]:
                    src = os.path.join(DATA_DIR, f)
                    if os.path.isdir(src):
                        shutil.copytree(src, os.path.join(dest, "data", f), dirs_exist_ok=True)
                    else:
                        shutil.copy2(src, os.path.join(dest, "data", f))
            if region == "Export" and not jp:  # (a build that had the Gemballa cars: their packs out of it)
                drop_gemballa(os.path.join(dest, "data"))
            make_mods(os.path.join(dest, "Super3DX+.app", "Contents", "Resources") if target == "macos" else dest)
        except PermissionError:
            say("\nThe game could not be updated because a file is in use: close the game (and any window showing that folder) and run setup again.")
            return 1
        write_info(dest, md5, region, game)
        say("Updated in %d minutes." % ((time.time() - t0) // 60))
    else:
        pk = os.path.join(built, "package")
        old = None
        if os.path.isdir(dest):  # replace the earlier build, keeping its saves
            while True:
                if os.path.isdir(os.path.join(dest, "save")):  # (again on each try: the game may have saved since)
                    shutil.copytree(os.path.join(dest, "save"), os.path.join(pk, "save"), dirs_exist_ok=True)
                if os.path.isdir(os.path.join(dest, "mods")):  # (the player's mods too)
                    shutil.copytree(os.path.join(dest, "mods"), os.path.join(pk, "mods"), dirs_exist_ok=True)
                old = move_aside(dest)
                if old:
                    break
                say("\nThe new build is finished, but the earlier one in\n\n    %s\n\ncannot be moved out of the way: something is using it. "
                    "Close the game, any File Explorer window showing that folder, and any command window opened in it, then try again." % dest)
                if not yes("Try again now?"):
                    say("\nYour earlier build and its saves are untouched. The new build is in\n\n    %s\n\n"
                        "To finish by hand: rename the old folder, then move that `package` folder to\n\n    %s\n\n"
                        "and copy the `save` folder from the old build into it." % (pk, dest))
                    return 1
        if bring_saves and not os.path.isdir(os.path.join(pk, "save")):
            shutil.copytree(bring_saves, os.path.join(pk, "save"), ignore=shutil.ignore_patterns("log*.txt", "perf.log"))
            say("Your saves from the other version were copied in.")
        os.replace(pk, dest)
        write_info(dest, md5, region, game)
        if old:
            shutil.rmtree(old, ignore_errors=True)
        say("Built in %d minutes." % ((time.time() - t0) // 60))
    exe = os.path.join(dest, "Fura3DXPlus.exe" if target == "windows" else "play.command" if target == "macos" else "play.sh")
    say("\nYour game is in this folder:\n\n    " + dest + "\n")
    say("To play: open that folder and %s. Your saves are kept in its `save` folder." %
        ("double-click Fura3DXPlus.exe" if target == "windows" else "double-click Fura3DXPlus.app (or run play.command)" if target == "macos" else "run play.sh"))
    say("To move the game to another PC, copy or zip that whole folder. Do not share it: it contains the game's data.")
    if region == "Japan":
        say("This is the Japan version, in Japanese. For English you need an Export copy of the game: run this again and choose it (or this folder,\n"
            "if the Export copy sits beside it). It is built as a separate Fura3DXPlus-Export folder, keeps the Gemballa cars from this one, "
            "and offers to copy your saves over.")
    else:
        say("To build the other version (Japan / Export), run this again and choose that game folder.")
    say("After a new version of Fura3DXPlus comes out, run this again: it only redoes what changed.")
    if yes("\nStart the game now?"):
        if target == "windows":
            os.startfile(exe)
        else:
            subprocess.Popen([exe])
    return 0


def _guided(which_one, jobs, extra=None, auto_yes=False):
    """the Raspberry Pi / Android / Switch setups (tools/setup_*.py): run after the main setup"""
    for stream in (sys.stdout, sys.stderr):
        try:
            stream.reconfigure(errors="replace")
        except Exception:
            pass
    try:
        if which_one == "switch-setup":
            mod = __import__("setup_switch")
            sys.exit(mod.run(os.path.abspath(__file__), jobs, extra, auto_yes))
        ensure_modules()
        mod = __import__("setup_pi" if which_one == "pi" else "setup_android")
        sys.exit(mod.run(os.path.abspath(__file__), jobs))
    except KeyboardInterrupt:
        sys.exit("\nStopped. Run it again whenever you like.")
    except SystemExit as e:
        if isinstance(e.code, str):
            say("\n" + "!" * 78 + "\n" + e.code.replace("build.py: ", "", 1) + "\n" + "!" * 78)
            sys.exit(1)
        raise
    except Exception:
        import traceback
        err = os.path.join(ROOT, "build", "logs", "setup-error.txt")
        os.makedirs(os.path.dirname(err), exist_ok=True)
        open(err, "w", encoding="utf-8").write(traceback.format_exc())
        say("\n" + "!" * 78 + "\nThe setup hit an unexpected problem (it is a bug in the setup, not your fault).\n"
            "Please open an issue at %s and attach this file:\n\n    %s\n" % (ISSUES, err) + "!" * 78)
        sys.exit(1)


def msys2_bash():
    """Find devkitPro's MSYS2 bash on Windows, even if it is not on PATH."""
    roots = [os.environ.get("DEVKITPRO"), r"C:\devkitPro", r"C:\devkitpro"]
    for root in roots:
        if not root:
            continue
        bash = os.path.join(root, "msys2", "usr", "bin", "bash.exe")
        if os.path.isfile(bash):
            return bash
    return None


def msys2_path(path):
    """C:\\Super3DXPlus -> /c/Super3DXPlus for an MSYS2 shell command line."""
    p = os.path.abspath(path).replace("\\", "/")
    if len(p) >= 2 and p[1] == ":":
        p = "/" + p[0].lower() + p[2:]
    return p


def switch_icon_path():
    """Return active Switch icon path: custom icon in output/switch/custom_icon.jpg if present, else default FDX icon."""
    custom = os.path.join(OUTPUT_DIR, "switch", "custom_icon.jpg")
    if os.path.isfile(custom):
        return custom
    return os.path.join(ROOT, "platform", "switch", "icon.jpg")


def install_switch_icon(src_path):
    """Install a custom Switch icon (any PNG/JPG/WEBP) into output/switch/custom_icon.jpg
    converted to Horizon OS / Sphaira-safe 256x256 8-bit RGB non-progressive baseline JFIF JPEG.
    Pass 'default' or 'reset' to revert to the tracked black FDX on white default."""
    dst = os.path.join(OUTPUT_DIR, "switch", "custom_icon.jpg")
    if not src_path:
        return switch_icon_path()
    norm = src_path.strip().strip('"').strip("'")
    if norm.lower() in ("default", "reset", "none"):
        if os.path.isfile(dst):
            os.remove(dst)
        say("Switch icon reset to default (black FDX on white).")
        return os.path.join(ROOT, "platform", "switch", "icon.jpg")
    norm = os.path.abspath(os.path.expanduser(norm))
    if not os.path.isfile(norm):
        die("custom icon file not found: %s" % norm)
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    try:
        from PIL import Image
    except ImportError:
        ensure_modules()
        from PIL import Image
    im = Image.open(norm)
    if im.mode in ("RGBA", "LA") or (im.mode == "P" and "transparency" in im.info):
        bg = Image.new("RGBA", im.size, (255, 255, 255, 255))
        im = Image.alpha_composite(bg, im.convert("RGBA")).convert("RGB")
    else:
        im = im.convert("RGB")
    w, h = im.size
    if w != h:
        side = min(w, h)
        im = im.crop(((w - side) // 2, (h - side) // 2, (w + side) // 2, (h + side) // 2))
    if im.size != (256, 256):
        im = im.resize((256, 256), Image.LANCZOS)
    im.save(dst, format="JPEG", quality=92, subsampling=0, progressive=False, optimize=False)
    say("Custom Switch icon installed -> %s (256x256 baseline RGB JPEG, %.1f KB)" % (dst, os.path.getsize(dst) / 1024.0))
    return dst


def make_debug_switch_icon(src_icon):
    """Create a 180-degree flipped (upside-down) 256x256 baseline RGB JPEG icon for Fura3DXPlus-debug.nro."""
    dst = os.path.join(OUTPUT_DIR, "switch", "debug_icon.jpg")
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    try:
        from PIL import Image
    except ImportError:
        ensure_modules()
        from PIL import Image
    im = Image.open(src_icon)
    if im.mode != "RGB":
        im = im.convert("RGB")
    if im.size != (256, 256):
        im = im.resize((256, 256), Image.LANCZOS)
    im = im.rotate(180)
    im.save(dst, format="JPEG", quality=92, subsampling=0, progressive=False, optimize=False)
    say("Debug Switch icon (180-deg flipped) -> %s (256x256 baseline RGB JPEG, %.1f KB)" % (dst, os.path.getsize(dst) / 1024.0))
    return dst


def make_edition_switch_icon(src_icon, text, dst):
    """An edition's NRO icon: the icon in use (default or custom) with a corner ribbon (LITE, TEST)."""
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    try:
        from PIL import Image
    except ImportError:
        ensure_modules()
        from PIL import Image
    sys.path.insert(0, os.path.join(ROOT, "tools"))
    from edition_ribbon import ribbon
    im = ribbon(Image.open(src_icon), text).convert("RGB").resize((256, 256), Image.LANCZOS)
    im.save(dst, format="JPEG", quality=92, subsampling=0, progressive=False, optimize=False)
    return dst


def switch_build(icon_arg=None, debug=False, deko3d=True, lite=False):
    """Build the Switch NRO (default: native deko3d; pass --mesa for legacy Mesa GLES2 fallback; --lite for vanilla Lite)."""
    for f in GENERATED:
        if not os.path.isfile(os.path.join(ROOT, f)):
            die("missing %s: run `python build.py data <arcade root>` first" % f)
    mkrcfn.ensure(ROOT)
    sys.path.insert(0, os.path.join(ROOT, "platform", "switch"))
    import build_switch
    # the recompiled physics' object goes with its source and the headers that shape every function's entry (rc_runtime.h,
    # rc_fn.h): make sees only phys_rc.c when a build folder lost its .d files, so a stale one is removed here
    phys_in = [f for f in (os.path.join(ROOT, "src", "phys", n) for n in ("phys_rc.c", "rc_runtime.h", "rc_fn.h")) if os.path.isfile(f)]
    for o in glob.glob(os.path.join(ROOT, "platform", "switch", "build*", "phys_rc.o")):
        if any(newer(f, o) for f in phys_in):
            os.remove(o)

    if deko3d:
        dksh_c = os.path.join(ROOT, "platform", "switch", "dkgl_dksh.c")
        vkprogs = os.path.join(ROOT, "tools", "vkprogs")
        vkglsl = os.path.join(ROOT, "tools", "vkglsl.py")
        newest = max([os.path.getmtime(os.path.join(vkprogs, x)) for x in os.listdir(vkprogs) if x.endswith(".txt")] + [os.path.getmtime(vkglsl)])
        if not os.path.isfile(dksh_c) or os.path.getmtime(dksh_c) < newest:
            say("Compiling Maxwell .dksh shader table -> %s ..." % dksh_c)
            run([sys.executable, vkglsl, "dksh", vkprogs, dksh_c], cwd=ROOT, env=build_switch.tool_env(build_switch.setup_dkp()) if os.name == "nt" else None)

    if icon_arg:
        install_switch_icon(icon_arg)
    icon_path = switch_icon_path()
    if lite:
        icon_path = make_edition_switch_icon(icon_path, "LITE", os.path.join(OUTPUT_DIR, "lite", "switch", "lite_icon.jpg"))
    if debug:
        icon_path = make_debug_switch_icon(icon_path)
    say("Switch icon: %s" % icon_path)

    if deko3d and debug:
        nro_name = "Fura3DXPlus-dk-debug.nro"
    elif deko3d and lite:
        nro_name = "Fura3DXPlusLite.nro"
    elif deko3d:
        nro_name = "Fura3DXPlus.nro"
    elif debug:
        nro_name = "Fura3DXPlus-debug.nro"
    elif lite:
        nro_name = "Fura3DXPlusLite-mesa.nro"
    else:
        nro_name = "Fura3DXPlus-mesa.nro"
    make_extra = ["USE_DEKO3D=%d" % (1 if deko3d else 0)]
    if debug:
        make_extra.append("DEBUG_BENCH=1")
    if lite:
        make_extra.append("FURA_LITE=1")
        src_phys_o = os.path.join(ROOT, "platform", "switch", "build", "phys_rc.o")
        dst_phys_dir = os.path.join(ROOT, "platform", "switch", "build-lite" if deko3d else "build-lite-mesa")
        dst_phys_o = os.path.join(dst_phys_dir, "phys_rc.o")
        if os.path.isfile(src_phys_o) and not os.path.isfile(dst_phys_o) and not any(newer(f, src_phys_o) for f in phys_in):
            os.makedirs(dst_phys_dir, exist_ok=True)
            shutil.copy2(src_phys_o, dst_phys_o)

    own = deko3d and not debug  # (the builds that build_switch.py can do without make)
    bash = msys2_bash() if os.name == "nt" and not own else None
    local_dkp = os.path.join(ROOT, "platform", "switch", ".devkitpro", "opt", "devkitpro")
    if bash:
        project = msys2_path(ROOT)
        icon_msys = msys2_path(icon_path)
        extra_str = (" " + " ".join(make_extra)) if make_extra else ""
        run([bash, "--login", "-c", 'cd "%s" && make -j%d -C platform/switch%s ICON="%s"' % (project, os.cpu_count() or 2, extra_str, icon_msys)], cwd=ROOT)
    elif os.name != "nt" and which("make") and (os.environ.get("DEVKITPRO") or os.path.isdir(os.path.join(local_dkp, "libnx"))):
        env = dict(os.environ)
        if not env.get("DEVKITPRO"):
            env["DEVKITPRO"] = local_dkp
            env["DEVKITA64"] = os.path.join(local_dkp, "devkitA64")
            env["PATH"] = (
                os.path.join(local_dkp, "tools", "bin")
                + os.pathsep
                + os.path.join(local_dkp, "devkitA64", "bin")
                + os.pathsep
                + env.get("PATH", "")
            )
        run(["make", "-j%d" % (os.cpu_count() or 2), "-C", os.path.join(ROOT, "platform", "switch")] + make_extra + ["ICON=" + icon_path], cwd=ROOT, env=env)
    elif own and (os.name == "nt" or build_switch.HOST in build_switch.DKP_HOSTS):
        env = dict(os.environ, FURA_SWITCH_ICON=icon_path)
        run([sys.executable, os.path.join(ROOT, "platform", "switch", "build_switch.py"), "build"] + (["--lite"] if lite else []), cwd=ROOT, env=env)
    else:
        if not which("make"):
            die("make not found: use devkitPro's MSYS2 shell, or build on Linux/macOS (see docs/SWITCH.md)")
        die("DEVKITPRO is not set: install devkitPro, devkitA64, libnx, switch-sdl2, switch-mesa and switch-zlib (see docs/SWITCH.md)")
    say("Switch build: platform/switch/%s" % nro_name)
    # Stage into output/[lite/]switch/Fura3DXPlus[Lite]/ without duplicating output/data/
    sw_folder = "Fura3DXPlusLite" if lite else "Fura3DXPlus"
    sw_dir = os.path.join(OUTPUT_DIR, "lite", "switch", sw_folder) if lite else os.path.join(OUTPUT_DIR, "switch", sw_folder)
    os.makedirs(sw_dir, exist_ok=True)
    shutil.copy2(os.path.join(ROOT, "platform", "switch", nro_name), os.path.join(sw_dir, nro_name))
    if debug:
        bench_flag = os.path.join(sw_dir, "bench.txt")
        with open(bench_flag, "w", encoding="utf-8", newline="\n") as f:
            f.write("25\n")
        say("staged Switch DEBUG build -> %s (with 180-deg flipped icon + bench.txt)" % os.path.join(sw_dir, nro_name))
    else:
        with open(os.path.join(sw_dir, "README.txt"), "w", encoding="utf-8", newline="\n") as f:
            f.write(
                "%s — Nintendo Switch Build\n"
                "Shared converted game data lives once at: output/data/\n\n"
                "To install on your Switch SD card:\n"
                "  1. Copy %s -> sdmc:/switch/%s/%s\n"
                "  2. Copy output/data/    -> sdmc:/switch/%s/data/\n"
                "  3. Launch via Title Takeover / Sphaira (Full RAM mode).\n"
                % ("Fura3DXPlus Lite" if lite else "Fura3DXPlus", nro_name, sw_folder, nro_name, sw_folder)
            )
        say("staged switch%s build -> %s (uses shared %s)" % (" (lite)" if lite else "", sw_dir, DATA_DIR))


def find_android_sdk():
    """Find an Android SDK containing build-tools, platforms, and ndk."""
    cands = [
        os.environ.get("ANDROID_HOME"),
        os.environ.get("ANDROID_SDK_ROOT"),
        os.path.expanduser("~/Android/Sdk"),
        os.path.expanduser("~/Library/Android/sdk"),
        os.path.join(os.environ.get("LOCALAPPDATA", ""), "Android", "Sdk") if os.name == "nt" else None,
        os.path.join(ROOT, ".super3dx", "android", "sdk"),
    ]
    for c in cands:
        if not c or not os.path.isdir(c):
            continue
        if all(os.path.isdir(os.path.join(c, sub)) and os.listdir(os.path.join(c, sub)) for sub in ("build-tools", "platforms", "ndk")):
            return c
    return None


def find_jdk():
    """Find a JDK containing javac and keytool."""
    cands = [os.environ.get("JAVA_HOME")]
    jc = shutil.which("javac")
    if jc:
        cands.append(os.path.dirname(os.path.dirname(os.path.realpath(jc))))
    cands.append(os.path.join(ROOT, ".super3dx", "android", "jdk"))
    ext = ".exe" if os.name == "nt" else ""
    for c in cands:
        if not c:
            continue
        if os.path.isfile(os.path.join(c, "bin", "javac" + ext)) and os.path.isfile(os.path.join(c, "bin", "keytool" + ext)):
            return c
    return None


def android_build(embed=True, icon_arg=None, novk=False, pkg=None, label=None, lite=False, abi="arm64", mini=False, out=None):
    """Build the Android APK(s) into output/[lite/]android/: abi "arm64" (Vulkan or GLES, Fura3DXPlus.apk), "armv7"
    (32-bit phones and Android TV boxes, GLES 3/2, Fura3DXPlus-armv7.apk) or "all" (both, as separate APKs)."""
    if abi == "all":
        return [android_build(embed, icon_arg, novk, pkg, label, lite, a, mini) for a in ("arm64", "armv7")]
    mkrcfn.ensure(ROOT)
    sdk = find_android_sdk()
    jdk = find_jdk()
    if not sdk:
        die("Android SDK (with build-tools 35+, a platform, and an NDK) not found.\n"
            "  Set ANDROID_HOME or install Android Studio SDK into ~/Android/Sdk (see docs/ANDROID.md).")
    if not jdk:
        die("JDK (javac + keytool) not found. Set JAVA_HOME or install OpenJDK 17+.")
    # Mini is the full game, Micro (mini and lite) the Lite one, each with a smaller copy of the data (tools/mini.py) and its own app id
    data_dir = os.path.join(OUTPUT_DIR, "mini", "data") if mini else DATA_DIR
    if embed and not os.path.isfile(os.path.join(data_dir, "menu.bin")):
        die("output/mini/data/ is not made yet — run .super3dx/venv/bin/python tools/mini.py first, or pass --no-embed." if mini else
            "output/data/ is not built yet — run data conversion first, or pass --no-embed for a lightweight APK.")
    if mini:
        pkg = pkg or ("com.furahan.fura3dxplus.micro" if lite else "com.furahan.fura3dxplus.mini")
        label = label or ("Fura3DXPlus Micro" if lite else "Fura3DXPlus Mini")
    out_dir = os.path.join(OUTPUT_DIR, "lite", "android") if lite else os.path.join(OUTPUT_DIR, "android")
    os.makedirs(out_dir, exist_ok=True)
    base_apk = ("Fura3DXPlus-Micro" if lite else "Fura3DXPlus-Mini") if mini else "Fura3DXPlusLite" if lite else "Fura3DXPlus"
    base_apk += "" if abi == "arm64" else "-" + abi
    out_apk = os.path.join(out_dir, (base_apk + ".apk") if embed else (base_apk + "-noembed.apk"))
    out_apk = out or out_apk
    cmd = [
        sys.executable, os.path.join(ROOT, "platform", "android", "build_apk.py"),
        "--sdk", sdk, "--jdk", jdk, "--out", out_apk,
        "--pkg", pkg or ("com.furahan.fura3dxplus.lite" if lite else "com.furahan.fura3dxplus"),
        "--label", label or ("Fura3DXPlus Lite" if lite else "Fura3DXPlus"),
    ]
    if lite:
        cmd.append("--lite")
    cmd += ["--abi", abi]
    if embed:
        cmd += ["--embed", data_dir]
    if novk:
        cmd.append("--novk")
    if icon_arg and icon_arg.strip().lower() != "default":
        cmd += ["--icon", icon_arg]
    elif icon_arg and icon_arg.strip().lower() == "default":
        cmd += ["--icon", os.path.join(ROOT, "platform", "switch", "icon.jpg")]
    run(cmd)
    say("staged android build -> %s" % out_apk)
    if not embed and not out and os.path.isfile(os.path.join(data_dir, "menu.bin")):  # (the zip the app imports)
        run([sys.executable, cmd[1], "--sdk", sdk, "--out", out_apk[:-len("-noembed.apk")] + "-data.zip", "--data-zip", data_dir])
    return out_apk


TEST_PLATFORMS = ("linux", "windows", "switch", "android")


def test_build(platforms, jobs):
    """The test version (docs/dev/TEST_VERSION.md) into output/test/<platform>/: the same game with its tests turned on, installed beside the usual one
    (its own app id, title id, name and save)."""
    top = os.path.join(OUTPUT_DIR, "test")
    for p in platforms:
        out = os.path.join(top, p)
        os.makedirs(out, exist_ok=True)
        if p in ("linux", "windows"):
            build_exe(p, None, "-O2", jobs)
            built = os.path.join(ROOT, "build", p)
            for f in ["Fura3DXPlus.exe", "SDL2.dll", *ANGLE_DLLS] if p == "windows" else ["Fura3DXPlus"]:
                shutil.copy2(os.path.join(built, f), os.path.join(out, f))
            if p == "windows":
                open(os.path.join(out, "play.bat"), "w", newline="\r\n").write(
                    '@echo off\ncd /d "%~dp0"\nif not exist save mkdir save\nset MT3DX_TESTS=1\n'
                    'Fura3DXPlus.exe "%~dp0..\\..\\data" --save "%~dp0save" %*\n')
            else:
                sh = os.path.join(out, "play.sh")
                open(sh, "w", newline="\n").write('#!/bin/sh\ncd "$(dirname "$0")" && mkdir -p save || exit 1\n'
                                                  'MT3DX_TESTS="${MT3DX_TESTS:-1}" ./Fura3DXPlus ../../data --save save "$@" 2>&1 | tee save/log.txt\n')
                os.chmod(sh, 0o755)
        elif p == "switch":
            switch_build()
            import build_switch  # (on the path since switch_build)
            made = [f for f in (os.path.join(d, "Fura3DXPlus.elf") for d in (build_switch.SWITCH_DIR, build_switch.OUT_DIR)) if os.path.isfile(f)]
            elf = max(made, key=os.path.getmtime)
            icon = make_edition_switch_icon(switch_icon_path(), "TEST", os.path.join(top, "test_icon.jpg"))
            dkp = build_switch.setup_dkp()
            env, tools = build_switch.tool_env(dkp), os.path.join(dkp, "tools", "bin")
            nacp = os.path.join(top, "test.nacp")
            folder = os.path.join(out, "Fura3DXPlus-Test")  # (goes to sdmc:/switch/ as it is)
            os.makedirs(folder, exist_ok=True)
            run([os.path.join(tools, "nacptool" + build_switch.EXE), "--create", "Fura3DXPlus Test", build_switch.APP_AUTHOR, build_switch.APP_VERSION, nacp,
                 "--titleid=0100F4A03D00DE00"], env=env)
            code, mark = open(elf, "rb").read(), b"fura-test-version:"  # (main_switch.c: its own save, the tests on)
            if code.count(mark + b"0") != 1:
                die("the Switch program has no mark for the test version")
            marked = os.path.join(top, "test.elf")
            open(marked, "wb").write(code.replace(mark + b"0", mark + b"1"))
            run([os.path.join(tools, "elf2nro" + build_switch.EXE), marked, os.path.join(folder, "Fura3DXPlus-Test.nro"), "--icon=" + icon, "--nacp=" + nacp], env=env)
            for f in (nacp, icon, marked):
                os.remove(f)
        else:
            android_build(embed=False, pkg="com.furahan.fura3dxplus.test", label="Fura3DXPlus Test", out=os.path.join(out, "Fura3DXPlus-Test.apk"))
            z = os.path.join(out, "Fura3DXPlus-data.zip")
            newest = max(os.path.getmtime(os.path.join(d, f)) for d, _, fs in os.walk(DATA_DIR) for f in fs)
            if not os.path.isfile(z) or os.path.getmtime(z) < newest:
                run([sys.executable, os.path.join(ROOT, "platform", "android", "build_apk.py"), "--out", z, "--data-zip", DATA_DIR])
        say("test version: %s" % out)
    open(os.path.join(top, "README.txt"), "w", encoding="utf-8", newline="\n").write(
        "Fura3DXPlus Test: the game with a list of tests, some run by themselves, some are played by hand. It stands beside the installed game and never touches\n"
        "its save. On a PC and the Switch it uses the installed game's DLC packs and mods: what a test imports or deletes there is changed for both.\n\n"
        "linux    run linux/play.sh (uses output/data)\n"
        "windows  run windows\\play.bat (uses output\\data)\n"
        "switch   copy the folder switch/Fura3DXPlus-Test to sdmc:/switch/ and start it with full memory. It uses the data of the installed Fura3DXPlus\n"
        "android  install android/Fura3DXPlus-Test.apk, copy Fura3DXPlus-data.zip to the phone and choose it at the first start\n\n"
        "Choose a test, watch it or do what the card says, then answer. By hand: pause, then hold the line at the bottom (or L3 + R3) to answer. A test goes on\n"
        "after the game was closed. You can stop and go on later. SEND THE RESULTS writes them to save/exports.\n"
        "For personal use only: never share the data.\n")


def main():
    os.environ["PYTHONUTF8"] = "1"  # every Python tool this starts reads and writes UTF-8 (the Windows default, cp1252, cannot hold the Japanese text)
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("cmd", nargs="?", default="wizard", choices=["wizard", "update", "pi", "android", "switch", "switch-setup", "gensrc", "refresh", "doctor", "setup-zig", "setup-sdl2", "data", "exe", "package", "all", "test"])
    ap.add_argument("arcade", nargs="?", help="the arcade dump: a folder with main and data/ (for data, all and wizard)")
    ap.add_argument("--platforms", default=",".join(TEST_PLATFORMS), help="test: which to build, comma separated (default: %(default)s)")
    ap.add_argument("--target", choices=["windows", "linux", "pi", "macos"], default=("windows" if os.name == "nt" else "macos" if platform.system() == "Darwin" else "linux"))
    ap.add_argument("--cc", help="the C compiler command to use (e.g. 'zig cc -target x86_64-windows-gnu')")
    ap.add_argument("-O", dest="opt", default="-O2", help="the optimisation flag (-O1 compiles quicker)")
    ap.add_argument("-j", dest="jobs", type=int, default=os.cpu_count() or 2, help="compiler processes at once")
    ap.add_argument("--no-media", action="store_true", help="data: skip the sounds, music and movies")
    ap.add_argument("--steps", default="", help="refresh: these quick conversion steps too (comma separated, build.py STEP_ONLY)")
    ap.add_argument("--full", action="store_true", help="wizard: rebuild everything even if the earlier build is up to date")
    ap.add_argument("-y", "--yes", dest="auto_yes", action="store_true", help="switch-setup: auto-accept prompts to install missing tools")
    ap.add_argument("--gemballa", metavar="JAPAN_DUMP", help="the Export version with the Gemballa cars from this Japan dump (data, all, gensrc, refresh; "
                    "wizard: answers its question, 'none' for none). tools/gemballa.py")
    ap.add_argument("--icon", metavar="IMAGE_PATH", help="switch/android: optional custom icon image, or 'default'")
    ap.add_argument("--no-embed", action="store_true", help="android: build lightweight APK without embedding output/data/ (push via adb)")
    ap.add_argument("--novk", action="store_true", help="android: use OpenGL ES (3, or 2 on older GPUs) instead of Vulkan")
    ap.add_argument("--abi", choices=["arm64", "armv7", "all"], default="arm64", help="android: arm64 (default), armv7 (32-bit phones / Android TV boxes, separate -armv7 APK) or all")
    ap.add_argument("--debug", action="store_true", help="switch: build separate debug/benchmark NRO with 180-deg flipped icon and distinct Title ID")
    ap.add_argument("--mesa", action="store_true", help="switch: use legacy Mesa GLES2 backend instead of default native deko3d")
    ap.add_argument("--lite", action="store_true", help="build Fura3DXPlus Lite (100%% vanilla Super3DX+ + platform/net fixes)")
    ap.add_argument("--mini", action="store_true", help="android: Fura3DXPlus Mini (full game, own app, the smaller data of tools/mini.py)")
    ap.add_argument("--micro", action="store_true", help="android: Fura3DXPlus Micro (Mini's data, Lite's code): --mini --lite")
    a = ap.parse_args()
    if a.micro:
        a.mini = a.lite = True
    if a.gemballa and a.cmd != "wizard":
        why = gemballa.problem(a.gemballa)
        if why:
            die("--gemballa: " + why)
        os.environ["SUPER3DX_GEMBALLA"] = gemballa.find_dump(a.gemballa)
    if a.cmd == "wizard":
        try:
            sys.exit(wizard(a.arcade, a.opt, a.jobs, a.full, a.gemballa))
        except KeyboardInterrupt:
            sys.exit("\nStopped. Run setup again whenever you like.")
        except SystemExit as e:  # a plain-language message from a helper (a failed download, a missing tool...)
            if isinstance(e.code, str):
                say("\n" + "!" * 78 + "\n" + e.code.replace("build.py: ", "", 1) + "\n" + "!" * 78)
                sys.exit(1)
            raise
        except Exception:
            import traceback
            err = os.path.join(ROOT, "build", "logs", "setup-error.txt")
            os.makedirs(os.path.dirname(err), exist_ok=True)
            open(err, "w", encoding="utf-8").write(traceback.format_exc())
            say("\n" + "!" * 78 + "\nThe setup hit an unexpected problem (it is a bug in the setup, not your fault).\n"
                "Please open an issue at %s and attach this file:\n\n    %s\n" % (ISSUES, err) + "!" * 78)
            sys.exit(1)
    if a.cmd == "update":
        sys.exit(0 if self_update() != "failed" else 1)
    if a.cmd == "gensrc":
        if not a.arcade:
            die("gensrc needs the arcade dump folder")
        pipeline("gen", a.arcade, "--phys")
        return
    if a.cmd in ("pi", "switch-setup"):
        _guided(a.cmd, a.jobs, a.arcade, a.auto_yes)
        return
    if a.cmd == "android":
        android_build(embed=not a.no_embed, icon_arg=a.icon, novk=a.novk, lite=a.lite, abi=a.abi, mini=a.mini)
        return
    if a.cmd == "test":
        wrong = [p for p in a.platforms.split(",") if p not in TEST_PLATFORMS]
        if wrong:
            die("test: no such platform: %s (there are %s)" % (", ".join(wrong), ", ".join(TEST_PLATFORMS)))
        test_build(a.platforms.split(","), a.jobs)
        return
    if a.cmd == "switch":
        switch_build(a.icon, debug=a.debug, deko3d=not a.mesa, lite=a.lite)
        return
    if a.cmd == "refresh":
        if not a.arcade:
            die("refresh needs the arcade dump folder")
        refresh(a.arcade, a.target, a.opt, a.jobs, [s for s in a.steps.split(",") if s])
        return
    if a.cmd == "doctor":
        doctor()
    elif a.cmd == "setup-zig":
        setup_zig()
    elif a.cmd == "setup-sdl2":
        setup_sdl2()
    elif a.cmd in ("data", "all"):
        if not a.arcade:
            die("%s needs the arcade dump folder" % a.cmd)
        why = identify(a.arcade)[3] if os.path.isfile(os.path.join(a.arcade, "main")) else None
        if why:  # (a Japan main in an Export folder: broken menus after an hour's conversion)
            die("this copy of the game will not work: " + why)
        progress("gen", "start")
        pipeline("gen", a.arcade, "--phys")
        progress("gen")
        if a.cmd == "all":  # (the player needs only what gen made: it compiles while the data converts)
            import threading
            built = {}

            def compile_player():
                try:
                    progress("compile", "start")
                    built["exe"] = build_exe(a.target, a.cc, a.opt, max(1, a.jobs // 2), lite=a.lite)
                    progress("compile")
                except SystemExit as e:
                    built["error"] = e
            th = threading.Thread(target=compile_player)
            th.start()
        try:
            pipeline("convert", a.arcade, *(["--no-media"] if a.no_media else []))
        finally:
            if a.cmd == "all":
                th.join()
        if a.cmd == "all" and "error" in built:
            raise built["error"]
    if a.cmd == "exe":
        build_exe(a.target, a.cc, a.opt, a.jobs, lite=a.lite)
    if a.cmd in ("package", "all"):
        package(a.target, lite=a.lite)


if __name__ == "__main__":
    main()
