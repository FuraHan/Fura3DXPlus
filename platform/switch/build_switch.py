#!/usr/bin/env python3
"""Self-contained Nintendo Switch (.nro) builder for Fura3DXPlus.
Uses system DEVKITPRO if available, or downloads a portable devkitPro toolchain
into platform/switch/.devkitpro/ on Linux x86_64.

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
APP_VERSION = "1.3.4"
APP_TITLEID = "0100F4A03D000000"

DKP_LINUX_BASE = "https://pkg.devkitpro.org/packages/linux/x86_64"
DKP_LIBS_BASE = "https://pkg.devkitpro.org/packages"

LINUX_PKGS = [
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

SRCS = [
    "platform/switch/main_switch.c",
    "platform/sdl2/wheel.c",
    "platform/sdl2/bgm.c",
    "platform/sdl2/movie.c",
    "src/app.c",
    "src/render.c",
    "src/hud.c",
    "src/car.c",
    "src/collide.c",
    "src/cmapphys.c",
    "src/sound.c",
    "src/anm.c",
    "src/menu.c",
    "src/bind.c",
    "src/lights.c",
    "src/spark.c",
    "src/stagefx.c",
    "src/trail.c",
    "src/haptic.c",
    "src/ffb.c",
    "src/net.c",
    "src/vs_host.c",
    "src/nat.c",
    "src/http.c",
    "src/cardkey.c",
    "src/tarank.c",
    "src/lobby.c",
    "src/stun.c",
    "src/punch.c",
    "src/savedata.c",
    "src/ghost.c",
    "src/title.c",
    "src/ai.c",
    "src/dlc.c",
    "src/phys/rc_runtime.c",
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


def extract_pkg(archive_path, dest_root):
    os.makedirs(dest_root, exist_ok=True)
    r = subprocess.run(
        ["tar", "-xf", archive_path, "-C", dest_root, "--exclude=.PKGINFO", "--exclude=.BUILDINFO", "--exclude=.MTREE", "--exclude=.INSTALL"],
        stdout=subprocess.DEVNULL,
        stderr=subprocess.PIPE,
        text=True,
    )
    if r.returncode != 0:
        die("failed to extract %s: %s" % (archive_path, r.stderr.strip()))


def find_dkp():
    env_dkp = os.environ.get("DEVKITPRO")
    candidates = ([env_dkp] if env_dkp else []) + [LOCAL_DKP, "/opt/devkitpro"]
    for candidate in candidates:
        if not candidate:
            continue
        gcc = os.path.join(candidate, "devkitA64", "bin", "aarch64-none-elf-gcc")
        sdl = os.path.join(candidate, "portlibs", "switch", "lib", "libSDL2.a")
        nx = os.path.join(candidate, "libnx", "lib", "libnx.a")
        elf2nro = os.path.join(candidate, "tools", "bin", "elf2nro")
        if all(os.path.isfile(p) for p in (gcc, sdl, nx, elf2nro)):
            return candidate
    return None


def setup_dkp():
    existing = find_dkp()
    if existing:
        has_dk = (
            os.path.isfile(os.path.join(existing, "libnx", "include", "deko3d.h"))
            or os.path.isfile(os.path.join(existing, "portlibs", "switch", "include", "deko3d.h"))
            or os.path.isfile(os.path.join(existing, "libnx", "lib", "libdeko3d.a"))
        )
        has_uam = os.path.isfile(os.path.join(existing, "tools", "bin", "uam"))
        has_curl = os.path.isfile(os.path.join(existing, "portlibs", "switch", "lib", "libcurl.a"))
        if has_dk and has_uam and has_curl:
            say("devkitPro ready at:", existing)
            return existing
        if existing != LOCAL_DKP:
            say("devkitPro ready at:", existing, "(note: install deko3d, uam and switch-curl via dkp-pacman)")
            return existing
        say("Updating portable devkitPro at %s with the missing packages (deko3d, uam, switch-curl)..." % existing)

    if platform.system() != "Linux" or platform.machine() not in ("x86_64", "AMD64"):
        die("portable devkitPro download is supported on Linux x86_64 only; install devkitPro manually and set DEVKITPRO (see docs/SWITCH.md)")

    cache_dir = os.path.join(LOCAL_DKP_ROOT, "cache")
    os.makedirs(cache_dir, exist_ok=True)

    linux_db = os.path.join(cache_dir, "dkp-linux.db")
    libs_db = os.path.join(cache_dir, "dkp-libs.db")
    download("%s/dkp-linux.db" % DKP_LINUX_BASE, linux_db)
    download("%s/dkp-libs.db" % DKP_LIBS_BASE, libs_db)

    linux_index = parse_pacman_db(linux_db)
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

    for p in LINUX_PKGS:
        if p not in linux_index:
            die("package %s not found in dkp-linux.db" % p)
        fn = linux_index[p]["filename"]
        pkg_file = os.path.join(cache_dir, fn)
        download("%s/%s" % (DKP_LINUX_BASE, fn), pkg_file)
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


def make_icon_jpg(dest_jpg, dkp):
    """Uses a user-supplied platform/switch/icon.jpg if present, else generates a placeholder or copies libnx default."""
    custom_jpg = os.path.join(SWITCH_DIR, "icon.jpg")
    if os.path.isfile(custom_jpg) and os.path.getsize(custom_jpg) > 0:
        os.makedirs(os.path.dirname(dest_jpg), exist_ok=True)
        shutil.copy2(custom_jpg, dest_jpg)
        return
    if os.path.isfile(dest_jpg) and os.path.getsize(dest_jpg) > 0:
        return
    os.makedirs(os.path.dirname(dest_jpg), exist_ok=True)
    default_jpg = os.path.join(dkp, "libnx", "default_icon.jpg")
    if os.path.isfile(default_jpg):
        shutil.copy2(default_jpg, dest_jpg)
        return
    die("could not find an icon.jpg (add platform/switch/icon.jpg or ensure libnx/default_icon.jpg exists)")


def newer(src, dst):
    return not os.path.exists(dst) or os.path.getmtime(src) > os.path.getmtime(dst)


def run(cmd, **kw):
    r = subprocess.run([str(c) for c in cmd], **kw)
    if r.returncode != 0:
        die("command failed (exit %d): %s" % (r.returncode, " ".join(str(c) for c in cmd[:6])))


def build_nro(opt="-O3", jobs=None):
    for f in GENERATED:
        if not os.path.isfile(os.path.join(ROOT, f)):
            die("missing %s: run `python3 build.py data <arcade dump>` or `./scripts/setup-switch.sh <arcade dump>` first" % f)

    dkp = setup_dkp()
    gcc = os.path.join(dkp, "devkitA64", "bin", "aarch64-none-elf-gcc")
    gxx = os.path.join(dkp, "devkitA64", "bin", "aarch64-none-elf-g++")
    nacptool = os.path.join(dkp, "tools", "bin", "nacptool")
    elf2nro = os.path.join(dkp, "tools", "bin", "elf2nro")
    specs = os.path.join(dkp, "libnx", "switch.specs")

    env = dict(os.environ)
    env["DEVKITPRO"] = dkp
    env["DEVKITA64"] = os.path.join(dkp, "devkitA64")
    env["PATH"] = (
        os.path.join(dkp, "devkitA64", "bin")
        + os.pathsep
        + os.path.join(dkp, "tools", "bin")
        + os.pathsep
        + env.get("PATH", "")
    )

    obj_dir = os.path.join(OUT_DIR, "obj")
    os.makedirs(obj_dir, exist_ok=True)

    arch = ["-march=armv8-a+crc+crypto", "-mtune=cortex-a57", "-mtp=soft", "-fPIE", "-fomit-frame-pointer", "-ffunction-sections", "-fdata-sections"]
    inc = [
        "-I" + os.path.join(SWITCH_DIR, "include"),
        "-I" + SWITCH_DIR,
        "-I" + os.path.join(ROOT, "src"),
        "-I" + os.path.join(ROOT, "src", "phys"),
        "-I" + os.path.join(ROOT, "platform", "sdl2"),
        "-I" + os.path.join(ROOT, "third_party", "stb"),
        "-I" + os.path.join(dkp, "portlibs", "switch", "include", "SDL2"),
        "-I" + os.path.join(dkp, "portlibs", "switch", "include"),
        "-I" + os.path.join(dkp, "libnx", "include"),
    ]
    cflags = (
        [opt, "-std=gnu99", "-Wall", "-Wno-unused-function", "-ffp-contract=off"]
        + arch
        + ["-D__SWITCH__", "-DRC_FPT=double", "-DWMMT_EGL", "-DNDEBUG", "-include", os.path.join(SWITCH_DIR, "nxport.h")]
        + inc
    )

    key = " ".join([gcc] + cflags)
    kf = os.path.join(OUT_DIR, "cflags.txt")
    if not os.path.exists(kf) or open(kf).read() != key:
        for o in glob.glob(os.path.join(obj_dir, "*.o")):
            os.remove(o)
        open(kf, "w").write(key)

    jobs_list = []
    phys_src = os.path.join(ROOT, "src", "phys", "phys_rc.c")
    phys_obj = os.path.join(obj_dir, "phys_rc.o")
    if newer(phys_src, phys_obj) or any(newer(os.path.join(ROOT, "src", "phys", h), phys_obj) for h in ("rc_runtime.h", "rc_fn.h") if os.path.isfile(os.path.join(ROOT, "src", "phys", h))):
        say("compiling recompiled arcade physics for Switch (ARMv8 Cortex-A57)...")
        jobs_list.append((phys_src, phys_obj, ["-w"]))

    objs = [phys_obj]
    hdrs = (
        glob.glob(os.path.join(ROOT, "src", "*.h"))
        + glob.glob(os.path.join(ROOT, "platform", "sdl2", "*.h"))
        + glob.glob(os.path.join(ROOT, "src", "phys", "*.h"))
        + glob.glob(os.path.join(SWITCH_DIR, "*.h"))
        + glob.glob(os.path.join(SWITCH_DIR, "include", "sys", "*.h"))
    )
    newest_hdr = max(os.path.getmtime(h) for h in hdrs)

    for s in SRCS:
        src_path = os.path.join(ROOT, s)
        o = os.path.join(obj_dir, os.path.splitext(os.path.basename(s))[0] + ".o")
        objs.append(o)
        if newer(src_path, o) or os.path.getmtime(o) < newest_hdr:
            jobs_list.append((src_path, o, []))

    if jobs_list:
        say("compiling %d source file(s)..." % len(jobs_list))
        with concurrent.futures.ThreadPoolExecutor(max_workers=jobs or os.cpu_count() or 4) as ex:
            futs = [
                ex.submit(run, [gcc] + cflags + extra + ["-c", src, "-o", dst], cwd=ROOT, env=env)
                for src, dst, extra in jobs_list
            ]
            for fut in concurrent.futures.as_completed(futs):
                fut.result()

    elf_path = os.path.join(OUT_DIR, "Fura3DXPlus.elf")
    nacp_path = os.path.join(OUT_DIR, "Fura3DXPlus.nacp")
    custom_icon = os.environ.get("FURA_SWITCH_ICON") or os.path.join(SDCARD_DIR, "custom_icon.jpg")
    icon_path = custom_icon if os.path.isfile(custom_icon) else os.path.join(SWITCH_DIR, "icon.jpg")
    if not os.path.isfile(icon_path):
        icon_path = os.path.join(OUT_DIR, "icon.jpg")
    nro_path = os.path.join(SWITCH_DIR, NRO_NAME)

    ldflags = (
        ["-specs=" + specs, "-g"]
        + arch
        + [
            "-Wl,--gc-sections",
            "-Wl,--wrap=bind_name",
            "-Wl,--wrap=bind_axis_name",
            "-Wl,--wrap=render_screen_env",
            "-Wl,--wrap=fopen",
            "-Wl,--wrap=rename",
            "-L" + os.path.join(dkp, "portlibs", "switch", "lib"),
            "-L" + os.path.join(dkp, "libnx", "lib"),
        ]
    )
    libs = [
        "-lSDL2",
        "-lEGL",
        "-lGLESv2",
        "-lglapi",
        "-ldrm_nouveau",
        "-lz",
        "-lnx",
        "-lm",
        "-lpthread",
        "-lstdc++",
    ]

    say("linking", elf_path, "...")
    run([gxx] + objs + ldflags + libs + ["-o", elf_path], cwd=ROOT, env=env)

    say("creating NACP metadata and icon (%s)..." % icon_path)
    if not os.path.isfile(icon_path):
        make_icon_jpg(icon_path, dkp)
    run([nacptool, "--create", APP_TITLE, APP_AUTHOR, APP_VERSION, nacp_path, "--titleid=" + APP_TITLEID], cwd=ROOT, env=env)

    say("building", nro_path, "...")
    run([elf2nro, elf_path, nro_path, "--icon=" + icon_path, "--nacp=" + nacp_path], cwd=ROOT, env=env)
    size_mb = os.path.getsize(nro_path) / (1024.0 * 1024.0)
    say("DONE: %s (%.2f MB)" % (nro_path, size_mb))
    return nro_path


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
    ap.add_argument("-O", dest="opt", default="-O3", help="optimization level (default: -O3)")
    ap.add_argument("-j", "--jobs", type=int, default=None, help="parallel compile jobs")
    args = ap.parse_args()

    if args.cmd == "setup-dkp":
        setup_dkp()
    elif args.cmd == "build":
        build_nro(args.opt, args.jobs)
    elif args.cmd == "package":
        package_sdcard()
    elif args.cmd == "clean-dkp":
        clean_dkp()
    else:
        build_nro(args.opt, args.jobs)
        package_sdcard()


if __name__ == "__main__":
    main()
