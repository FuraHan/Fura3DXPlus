#!/usr/bin/env python3
"""Self-contained Nintendo Switch (.nro) builder for Fura3DXPlus.
Uses system DEVKITPRO if available, or downloads a portable devkitPro toolchain
into platform/switch/.devkitpro/ on 64-bit Linux and Windows. Its build needs no make and no MSYS2.

Usage:
    python3 platform/switch/build_switch.py                 # build Fura3DXPlus.nro and stage SD card folder
    python3 platform/switch/build_switch.py setup-dkp       # download portable devkitA64 + libnx + switch-sdl2 + switch-mesa
    python3 platform/switch/build_switch.py build           # compile platform/switch/Fura3DXPlus.nro
    python3 platform/switch/build_switch.py package         # stage output-switch/switch/Fura3DXPlus/
    python3 platform/switch/build_switch.py clean-dkp       # remove platform/switch/.devkitpro to reclaim disk space
"""
import argparse
import concurrent.futures
import glob
import os
import platform
import re
import shutil
import subprocess
import sys
import tarfile
import urllib.request

SWITCH_DIR = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(SWITCH_DIR))
LOCAL_DKP_ROOT = os.path.join(SWITCH_DIR, ".devkitpro")
LOCAL_DKP = os.path.join(LOCAL_DKP_ROOT, "opt", "devkitpro")
OUT_DIR = os.path.join(SWITCH_DIR, "out")
SDCARD_DIR = os.path.join(ROOT, "output", "switch")
NRO_NAME = "Fura3DXPlus.nro"
APP_TITLE = "Fura3DXPlus"
APP_AUTHOR = "FuraHan"
APP_VERSION = "1.7.2"
APP_TITLEID = "0100F4A03D000000"

DKP_LIBS_BASE = "https://pkg.devkitpro.org/packages"

HOST = (platform.system(), platform.machine())
DKP_HOSTS = {("Linux", "x86_64"): ("linux/x86_64", "dkp-linux.db"), ("Windows", "AMD64"): ("windows/x86_64", "dkp-windows.db")}
WINDOWS = os.name == "nt"
EXE = ".exe" if WINDOWS else ""

HOST_PKGS = [
    "devkita64-binutils",
    "devkita64-gcc",
    "general-tools",
    "switch-tools",
    "uam",
]
LIBS_PKGS = [
    "devkita64-newlib",
    "devkita64-rules",
    "libnx",
    "deko3d",
    "switch-zlib",
    "switch-curl",
    "switch-libdrm_nouveau",
    "switch-mesa",
    "switch-sdl2",
]

GENERATED = ["src/phys/phys_rc.c", "src/phys/rc_addr.h", "src/cardb.h"]


def say(*a):
    print(*a, flush=True)


def die(msg):
    sys.exit("build_switch.py: " + msg)


def download(url, dest):
    os.makedirs(os.path.dirname(dest), exist_ok=True)
    if os.path.isfile(dest) and os.path.getsize(dest) > 0:
        return
    say("downloading", url)
    part = dest + ".part"
    if shutil.which("curl"):
        r = subprocess.run(
            ["curl", "-L", "--fail", "-sS", "--connect-timeout", "30", "-A", "pacman/6.0", "-o", part, url]
        )
        if r.returncode == 0 and os.path.isfile(part) and os.path.getsize(part) > 0:
            os.replace(part, dest)
            return
    try:
        req = urllib.request.Request(url, headers={"User-Agent": "pacman/6.0"})
        with urllib.request.urlopen(req, timeout=120) as resp, open(part, "wb") as f:
            shutil.copyfileobj(resp, f)
        os.replace(part, dest)
    except Exception as e:
        try:
            os.remove(part)
        except OSError:
            pass
        die("could not download %s: %s" % (url, e))


def parse_pacman_db(db_path):
    """Returns dict: pkgname -> {'filename': str, 'depends': [str]}"""
    pkgs = {}
    with tarfile.open(db_path, "r:*") as tf:
        for member in tf.getmembers():
            if not member.isfile() or not member.name.endswith("/desc"):
                continue
            content = tf.extractfile(member).read().decode("utf-8", errors="replace")
            lines = [line.strip() for line in content.splitlines()]
            info = {"depends": []}
            i = 0
            while i < len(lines):
                if lines[i] == "%NAME%" and i + 1 < len(lines):
                    info["name"] = lines[i + 1]
                    i += 2
                elif lines[i] == "%FILENAME%" and i + 1 < len(lines):
                    info["filename"] = lines[i + 1]
                    i += 2
                elif lines[i] == "%DEPENDS%":
                    i += 1
                    while i < len(lines) and lines[i] and not lines[i].startswith("%"):
                        dep = lines[i].split(">")[0].split("<")[0].split("=")[0].strip()
                        if dep:
                            info["depends"].append(dep)
                        i += 1
                else:
                    i += 1
            if "name" in info and "filename" in info:
                pkgs[info["name"]] = info
    return pkgs


def open_pkg(path):
    """a devkitPro package (.xz or .zst) as a tarfile"""
    if not path.endswith(".zst"):
        return tarfile.open(path)
    if sys.version_info >= (3, 14):  # (the first Python that reads .zst itself)
        return tarfile.open(path, "r:zst")
    try:
        import zstandard
    except ImportError:
        run([sys.executable, "-m", "pip", "install", "--disable-pip-version-check", "zstandard"])
        import importlib
        importlib.invalidate_caches()
        import zstandard
    return tarfile.open(fileobj=zstandard.ZstdDecompressor().stream_reader(open(path, "rb"), read_across_frames=True, closefd=True), mode="r|")


def extract_pkg(archive_path, dest_root):
    os.makedirs(dest_root, exist_ok=True)
    if WINDOWS:  # (its own tar cannot read .zst before Windows 11)
        with open_pkg(archive_path) as t:
            for m in t:
                if "/include/c++/" in m.name:  # (the build is all C; these are the paths that pass Windows' 260 letters)
                    continue
                if m.name.startswith("opt/") and m.islnk():  # (as, ld and others; a copy, because not every drive has links)
                    shutil.copy2(os.path.join(dest_root, m.linkname), os.path.join(dest_root, m.name))
                elif m.name.startswith("opt/") and (m.isdir() or m.isfile()):
                    t.extract(m, dest_root, **({"filter": "data"} if hasattr(tarfile, "data_filter") else {}))
        return
    r = subprocess.run(
        ["tar", "-xf", archive_path, "-C", dest_root, "--exclude=.PKGINFO", "--exclude=.BUILDINFO", "--exclude=.MTREE", "--exclude=.INSTALL"],
        stdout=subprocess.DEVNULL,
        stderr=subprocess.PIPE,
        text=True,
    )
    if r.returncode != 0:
        die("failed to extract %s: %s" % (archive_path, r.stderr.strip()))


NEEDED = ["devkitA64/bin/aarch64-none-elf-gcc", "tools/bin/elf2nro", "tools/bin/uam", "libnx/lib/libnx.a", "libnx/lib/libdeko3d.a",
          "portlibs/switch/lib/libSDL2.a", "portlibs/switch/lib/libcurl.a", "portlibs/switch/lib/libz.a", "portlibs/switch/include/GLES2/gl2.h"]


def complete(dkp):
    """whether everything the build needs is in this devkitPro folder"""
    return all(os.path.isfile(os.path.join(dkp, *n.split("/")) + (EXE if "/bin/" in n else "")) for n in NEEDED)


def find_dkp():
    # (on Windows devkitPro's installer sets DEVKITPRO to /opt/devkitpro, a path only its MSYS2 knows)
    places = [os.environ.get("DEVKITPRO"), LOCAL_DKP, "C:\\devkitPro" if WINDOWS else "/opt/devkitpro"]
    return next((p for p in places if p and complete(p)), None)


def tool_env(dkp):
    path = [os.path.join(dkp, "devkitA64", "bin"), os.path.join(dkp, "tools", "bin"), os.environ.get("PATH", "")]
    return dict(os.environ, DEVKITPRO=dkp, DEVKITA64=os.path.join(dkp, "devkitA64"), PATH=os.pathsep.join(path))


def setup_dkp():
    existing = find_dkp()
    if existing:
        say("devkitPro ready at:", existing)
        return existing
    if HOST not in DKP_HOSTS:
        die("devkitPro can only be downloaded on 64-bit Linux and Windows PCs; install it yourself with its Switch packages (docs/platforms/SWITCH.md)")
    if WINDOWS and len(ROOT) > 120:  # (the compiler adds up to 131 letters, and Windows stops at 260)
        die("this folder's path is too long for the Switch compiler: move the folder to a shorter one, such as C:\\Fura3DXPlus (now: %s)" % ROOT)
    host_dir, host_name = DKP_HOSTS[HOST]
    host_base = "%s/%s" % (DKP_LIBS_BASE, host_dir)

    cache_dir = os.path.join(LOCAL_DKP_ROOT, "cache")
    os.makedirs(cache_dir, exist_ok=True)

    host_db = os.path.join(cache_dir, host_name)
    libs_db = os.path.join(cache_dir, "dkp-libs.db")
    download("%s/%s" % (host_base, host_name), host_db)
    download("%s/dkp-libs.db" % DKP_LIBS_BASE, libs_db)

    host_index = parse_pacman_db(host_db)
    libs_index = parse_pacman_db(libs_db)

    wanted_libs = []
    seen = set()

    def add_lib(name):
        if name in seen or name not in libs_index:
            return
        seen.add(name)
        for dep in libs_index[name]["depends"]:
            add_lib(dep)
        wanted_libs.append(name)

    for p in LIBS_PKGS:
        if p not in libs_index:
            die("package %s not found in dkp-libs.db" % p)
        add_lib(p)

    for p in HOST_PKGS:
        if p not in host_index:
            die("package %s not found in %s" % (p, host_name))
        fn = host_index[p]["filename"]
        pkg_file = os.path.join(cache_dir, fn)
        download("%s/%s" % (host_base, fn), pkg_file)
        say("unpacking", p, "...")
        extract_pkg(pkg_file, LOCAL_DKP_ROOT)

    for p in wanted_libs:
        fn = libs_index[p]["filename"]
        pkg_file = os.path.join(cache_dir, fn)
        download("%s/%s" % (DKP_LIBS_BASE, fn), pkg_file)
        say("unpacking", p, "...")
        extract_pkg(pkg_file, LOCAL_DKP_ROOT)

    shutil.rmtree(cache_dir, ignore_errors=True)

    dkp = find_dkp()
    if not dkp:
        die("devkitPro packages were unpacked into %s, but required binaries/libraries were not found" % LOCAL_DKP)
    say("portable devkitPro installed in:", dkp)
    return dkp


def newer(src, dst):
    return not os.path.exists(dst) or os.path.getmtime(src) > os.path.getmtime(dst)


def run(cmd, **kw):
    r = subprocess.run([str(c) for c in cmd], **kw)
    if r.returncode != 0:
        die("command failed (exit %d): %s" % (r.returncode, " ".join(str(c) for c in cmd[:6])))


def make_var(mk, name, **known):
    """a variable of the Makefile, with the others in it filled in; of several definitions the first (deko3d's, Full's)"""
    if name in known:
        return known[name]
    m = re.search(r"(?m)^%s[ \t]*(?::=|\?=|=)[ \t]*(.*)$" % name, mk)
    value = m.group(1) if m else ""
    return re.sub(r"\$\((\w+)\)", lambda v: make_var(mk, v.group(1), **known), value)


def plan(dkp, lite=False):
    """what the Makefile would run for the deko3d build: {srcs, cflags, ldflags, libs}. It is read from the Makefile, so that there is one list
    (tools/test/switch_build_test.py compares the two)"""
    with open(os.path.join(SWITCH_DIR, "Makefile"), encoding="utf-8") as f:
        mk = f.read().replace("\\\n", " ")
    slash = lambda p: p.replace(os.sep, "/")  # noqa: E731 (gcc takes / on Windows too)
    dkp, here = slash(dkp), slash(SWITCH_DIR)
    ports, nx = dkp + "/portlibs/switch", dkp + "/libnx"
    known = {"DEFINES": "-DFURA_LITE" if lite else "", "SDL_CFLAGS": "-D_REENTRANT"}
    # (split into words before the folders are filled in: those may have spaces)
    dirs = {k: "$(%s)" % k for k in ("TOPDIR", "DEVKITPRO")}
    words = lambda name: [w.replace("$(TOPDIR)", here).replace("$(DEVKITPRO)", dkp) for w in make_var(mk, name, **dict(known, **dirs)).split()]  # noqa: E731
    skip = words("EXCL_CFILES") + (re.search(r"(?m)^EXCL_CFILES[ \t]*\+=(.*)$", mk).group(1).split() if lite else [])
    srcs = [c for d in words("SOURCES") for c in sorted(glob.glob(os.path.join(os.path.normpath(os.path.join(SWITCH_DIR, d)), "*.c"))) if os.path.basename(c) not in skip]
    inc = ["-I" + slash(os.path.normpath(os.path.join(SWITCH_DIR, d))) for d in words("INCLUDES")] + ["-I%s/include" % ports, "-I%s/include" % nx, "-I%s/include/SDL2" % ports]
    return {"srcs": srcs, "cflags": words("CFLAGS") + inc,
            "ldflags": ["-specs=%s/switch.specs" % nx, "-g"] + words("ARCH") + ["-Wl,--gc-sections"] + words("WRAP_FLAGS"),
            "libs": ["-L%s/lib" % ports, "-L%s/lib" % nx] + words("GFX_LIBS")}


def build_nro(lite=False, jobs=None):
    """the deko3d build without make (Windows, or a Linux without it)"""
    for f in GENERATED:
        if not os.path.isfile(os.path.join(ROOT, f)):
            die("missing %s: convert the game's data first (setup.py --mode data)" % f)
    dkp = setup_dkp()
    env = tool_env(dkp)
    tool = lambda *p: os.path.join(dkp, *p) + EXE  # noqa: E731
    gcc = tool("devkitA64", "bin", "aarch64-none-elf-gcc")
    p = plan(dkp, lite)

    obj_dir = os.path.join(OUT_DIR, "obj-lite" if lite else "obj")
    os.makedirs(obj_dir, exist_ok=True)
    key = "\n".join([gcc] + p["cflags"])
    kf = os.path.join(obj_dir, "cflags.txt")
    if not os.path.isfile(kf) or open(kf, encoding="utf-8").read() != key:
        for o in glob.glob(os.path.join(obj_dir, "*.o")):
            os.remove(o)
        with open(kf, "w", encoding="utf-8") as f:
            f.write(key)

    phys_deps = [os.path.join(ROOT, "src", "phys", n) for n in ("phys_rc.c", "rc_runtime.h", "rc_fn.h")]
    hdrs = [h for d in ("src", "src/phys", "platform/sdl2", "platform/switch", "platform/switch/include/sys") for h in glob.glob(os.path.join(ROOT, *d.split("/"), "*.h"))]
    old = lambda o, deps: not os.path.isfile(o) or any(newer(d, o) for d in deps if os.path.isfile(d))  # noqa: E731
    objs, todo = [], []
    for src in p["srcs"]:
        name = os.path.splitext(os.path.basename(src))[0]
        o = os.path.join(obj_dir, name + ".o")
        objs.append(o)
        phys = name == "phys_rc"
        if old(o, phys_deps if phys else [src] + hdrs):
            other = os.path.join(OUT_DIR, "obj" if lite else "obj-lite", name + ".o")  # (the same in both editions, and it takes minutes)
            if phys and not old(other, phys_deps):
                shutil.copy2(other, o)
            else:
                todo.append((src, o))
    todo.sort(key=lambda t: not t[1].endswith("phys_rc.o"))  # (the long one first)

    def compile_one(src, o):
        run([gcc] + p["cflags"] + ["-c", src, "-o", o + ".part"], cwd=ROOT, env=env)
        os.replace(o + ".part", o)  # (one cut off is not taken for done)

    if todo:
        say("compiling %d files for the Switch (the arcade's physics alone takes several minutes)..." % len(todo))
        with concurrent.futures.ThreadPoolExecutor(max_workers=jobs or os.cpu_count() or 4) as ex:
            futs = {ex.submit(compile_one, *t): t for t in todo}
            try:
                for i, fut in enumerate(concurrent.futures.as_completed(futs), 1):
                    fut.result()
                    say("[%d/%d] %s" % (i, len(todo), os.path.basename(futs[fut][0])))
            except BaseException:
                ex.shutdown(cancel_futures=True)
                raise

    name = "Fura3DXPlusLite" if lite else "Fura3DXPlus"
    elf, nacp, nro = (os.path.join(OUT_DIR, name + ".elf"), os.path.join(OUT_DIR, name + ".nacp"), os.path.join(SWITCH_DIR, name + ".nro"))
    say("linking", name, "...")
    run([tool("devkitA64", "bin", "aarch64-none-elf-g++")] + p["ldflags"] + objs + p["libs"] + ["-o", elf], cwd=ROOT, env=env)
    icon = os.environ.get("FURA_SWITCH_ICON") or os.path.join(SWITCH_DIR, "icon.jpg")
    if not os.path.isfile(icon):
        icon = os.path.join(dkp, "libnx", "default_icon.jpg")
    run([tool("tools", "bin", "nacptool"), "--create", "Fura3DXPlus Lite" if lite else APP_TITLE, APP_AUTHOR, APP_VERSION, nacp,
         "--titleid=" + ("0100F4A03D000001" if lite else APP_TITLEID)], cwd=ROOT, env=env)
    run([tool("tools", "bin", "elf2nro"), elf, nro, "--icon=" + icon, "--nacp=" + nacp], cwd=ROOT, env=env)
    say("DONE: %s (%.2f MB)" % (nro, os.path.getsize(nro) / (1024.0 * 1024.0)))
    return nro


def package_sdcard():
    nro_path = os.path.join(SWITCH_DIR, NRO_NAME)
    if not os.path.isfile(nro_path):
        nro_path = build_nro()

    app_dir = os.path.join(SDCARD_DIR, "Fura3DXPlus")
    os.makedirs(app_dir, exist_ok=True)
    dst_nro = os.path.join(app_dir, NRO_NAME)
    shutil.copy2(nro_path, dst_nro)
    with open(os.path.join(app_dir, "README.txt"), "w", encoding="utf-8", newline="\n") as f:
        f.write(
            "Fura3DXPlus — Nintendo Switch Release\n"
            "=====================================\n"
            "Shared converted game data lives once at: output/data/\n\n"
            "To install on your Switch SD card (sdmc:/):\n"
            "  1. Copy Fura3DXPlus.nro   -> sdmc:/switch/Fura3DXPlus/Fura3DXPlus.nro\n"
            "  2. Copy output/data/      -> sdmc:/switch/Fura3DXPlus/data/\n"
            "  3. Launch via Title Takeover / Sphaira (Full RAM mode)!\n"
        )

    say("")
    say("======================================================================")
    say("Switch output ready (no duplicate data/ inside):")
    say("  NRO binary : %s" % dst_nro)
    say("  Shared data: %s" % os.path.join(ROOT, "output", "data"))
    say("")
    say("To install on your Switch SD card (sdmc:/):")
    say("  1. Copy %s -> sdmc:/switch/Fura3DXPlus/%s" % (dst_nro, NRO_NAME))
    say("  2. Copy output/data/ -> sdmc:/switch/Fura3DXPlus/data/")
    say("  3. Launch via Title Takeover / Sphaira (Full RAM mode)!")
    say("======================================================================")


def clean_dkp():
    if os.path.isdir(LOCAL_DKP_ROOT):
        say("removing portable devkitPro toolchain at", LOCAL_DKP_ROOT, "...")
        shutil.rmtree(LOCAL_DKP_ROOT)
        say("DONE: portable toolchain removed.")
    else:
        say("nothing to remove (%s does not exist)." % LOCAL_DKP_ROOT)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("cmd", nargs="?", default="all", choices=("all", "setup-dkp", "build", "package", "clean-dkp"))
    ap.add_argument("--lite", action="store_true", help="the Lite edition")
    ap.add_argument("-j", "--jobs", type=int, default=None, help="parallel compile jobs")
    args = ap.parse_args()

    if args.cmd == "setup-dkp":
        setup_dkp()
    elif args.cmd == "build":
        build_nro(args.lite, args.jobs)
    elif args.cmd == "package":
        package_sdcard()
    elif args.cmd == "clean-dkp":
        clean_dkp()
    else:
        build_nro(args.lite, args.jobs)
        package_sdcard()


if __name__ == "__main__":
    main()
