#!/usr/bin/env python3
"""Builds the Android app (the same as build.sh, in Python, so it also runs on Windows and macOS): an arm64-v8a (or, with --abi armv7, armeabi-v7a) APK for Android 9+, Vulkan through
src's GLES calls translated by platform/android/vkgl.c, AAudio sound. No Gradle: the SDK's build-tools and the NDK.

    python platform/android/build_apk.py --sdk <Android SDK> --jdk <JDK 17> --out <file.apk> [--pkg com.wmmt.port.export --label "Name"] [--embed <data folder>] [--icon <picture>]

  --sdk    the Android SDK (build-tools 35 or newer, a platform, an NDK in ndk/)
  --jdk    a JDK 17 or newer (javac, keytool)
  --embed  put the converted data folder inside the APK (one self-contained file of about 1 GB; the app copies it to its own storage on first start)
  --pkg / --label   another application id and name, so two builds (Japan, Export) install side by side
  --novk   OpenGL ES (3, or 2 on older GPUs) instead of Vulkan
  --abi    arm64 (default: arm64-v8a) or armv7 (armeabi-v7a, 32-bit phones and Android TV boxes; always OpenGL ES)
  --icon   a picture for the app's icon (PNG, JPG or WebP, square is best: cropped to a square from its middle); without it a plain placeholder
  --keystore  the signing key (made if it does not exist). An update only installs over an app signed with the SAME key, so keep it.

Needs the generated sources (build.py gensrc <game folder>) and tools/vkprogs. It installs nothing."""
import argparse
import glob
import io
import os
import re
import shutil
import time
import subprocess
import sys
import zipfile

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "tools"))
import leftovers  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
API = 28
WIN = os.name == "nt"
TERMUX = os.environ.get("PREFIX", "").startswith("/data/data/com.termux")  # building on the phone itself, in Termux (docs/ANDROID_ON_DEVICE.md)
NATIVE_SRCS = ("platform/android/main_android.c platform/sdl2/bgm.c src/app.c src/render.c src/hud.c src/car.c src/ai.c src/dlc.c src/cardlc.c src/track.c src/freecam.c src/camhit.c src/capture.c src/replay.c src/pose.c src/collide.c src/cmapphys.c src/sound.c src/anm.c "
               "src/menu.c src/bind.c src/lights.c src/spark.c src/stagefx.c src/trail.c src/haptic.c src/ffb.c src/net.c src/vs_host.c src/nat.c src/http.c src/cardkey.c src/tarank.c src/lobby.c src/stun.c src/punch.c src/savedata.c src/s3mod.c src/anytext.c src/toogg.c src/music.c src/livery.c src/ztnx_ipc.c src/title.c src/ghost.c src/phys/rc_runtime.c").split()
STORE_PASS = "super3dxdebug"


def say(*a):
    print(*a, flush=True)


def vkey(name):
    return [int(x) if x.isdigit() else 0 for x in re.split(r"[.\-]", name)]


def latest(folder):
    names = [n for n in os.listdir(folder) if not n.startswith(".")]
    if not names:
        raise SystemExit("%s is empty" % folder)
    return sorted(names, key=vkey)[-1]


def tool(directory, name, kinds=(".exe", ".bat", ".cmd", "")):
    """an executable in directory: name.exe / name.bat on Windows, name elsewhere (in Termux: the one on the PATH, `pkg install` put it there)"""
    if directory is None:
        p = shutil.which(name)
        if not p:
            raise SystemExit("%s was not found: in Termux run `pkg install aapt2 apksigner d8 openjdk-17 clang vulkan-headers vulkan-loader-android shaderc`" % name)
        return p
    for k in kinds:
        p = os.path.join(directory, name + k)
        if os.path.isfile(p):
            return p
    raise SystemExit("%s was not found in %s: is the Android SDK complete? (build-tools 35+, a platform and an NDK are needed)" % (name, directory))


def run(cmd, **kw):
    r = subprocess.run([str(c) for c in cmd], cwd=kw.pop("cwd", ROOT), **kw)
    if r.returncode:
        raise SystemExit("a build command failed (exit code %d): %s ...\n  Its own message is just above." % (r.returncode, " ".join(str(c) for c in cmd[:3])))


def newer(a, b):
    return not os.path.exists(b) or os.path.getmtime(a) > os.path.getmtime(b)


def depfile_deps(d):
    """the files a compiler -MMD .d file lists (its target dropped), or None when there is no readable .d"""
    try:
        text = open(d, encoding="utf-8", errors="replace").read()
    except OSError:
        return None
    text = text.replace("\\\n", " ")
    _, _, rest = text.partition(": ")
    return [p.replace("\\ ", " ") for p in re.split(r"(?<!\\)\s+", rest.strip()) if p]


def obj_stale(src, obj):
    """an object needs compiling: missing, older than its source, or older than a header its .d names (no .d: compile)"""
    if newer(src, obj):
        return True
    deps = depfile_deps(obj[:-2] + ".d")
    if deps is None:
        return True
    mt = os.path.getmtime(obj)
    for p in deps:
        full = p if os.path.isabs(p) else os.path.join(ROOT, p)
        if not os.path.exists(full) or os.path.getmtime(full) > mt:
            return True
    return False


VERSION_CODE, VERSION_NAME = "32", "1.7.3-fura"

# The parts of the app that are the port's own and the same on every build, made once on a PC (--make-prebuilt) and kept in the code: the Java side
# (classes.dex), the resources and manifest for the two usual apps, and the Vulkan programs as SPIR-V. With them a build on the phone needs only
# clang and Python (no Java, d8, aapt2, apksigner, shader compiler or Android platform download). They are used while their inputs are unchanged
# (prebuilt/stamp.json): a change to the Java, the manifest, the programs or the version without a new --make-prebuilt falls back to the tools.
PREBUILT = os.path.join(ROOT, "platform", "android", "prebuilt")
PREBUILT_APPS = {"com.furahan.fura3dxplus": "Fura3DXPlus", "com.furahan.fura3dxplus.lite": "Fura3DXPlus Lite",
                 "com.furahan.fura3dxplus.mini": "Fura3DXPlus Mini",
                 "com.furahan.fura3dxplus.micro": "Fura3DXPlus Micro"}
# the editions whose icon carries a corner ribbon (tools/edition_ribbon.py), over the default art or an --icon picture alike
EDITIONS = {"com.furahan.fura3dxplus.lite": "LITE", "com.furahan.fura3dxplus.mini": "MINI",
            "com.furahan.fura3dxplus.micro": "MICRO", "com.furahan.fura3dxplus.test": "TEST"}


def prebuilt_inputs():
    import hashlib
    h = hashlib.sha256((VERSION_CODE + VERSION_NAME + repr(sorted(PREBUILT_APPS.items()))).encode())
    files = ["platform/android/AndroidManifest.xml", "platform/android/java/com/wmmt/port/MainActivity.java", "tools/vkglsl.py"]
    files += sorted(os.path.relpath(f, ROOT).replace(os.sep, "/") for f in glob.glob(os.path.join(ROOT, "tools", "vkprogs", "*")))
    for f in files:
        h.update(f.encode() + b"\0" + open(os.path.join(ROOT, f), "rb").read().replace(b"\r\n", b"\n"))
    return h.hexdigest()


def prebuilt_ok(pkg, label, vulkan):
    """whether the prebuilt parts fit this build: made from today's inputs, for this app id and name (no --label: the prebuilt one's)"""
    import json
    if not vulkan or pkg not in PREBUILT_APPS or label not in (None, PREBUILT_APPS[pkg]):
        return False
    try:
        stamp = json.load(open(os.path.join(PREBUILT, "stamp.json")))
    except (OSError, ValueError):
        return False
    need = ("classes.dex", "vkgl_spv.c.gz", "res-%s.ap_" % pkg)
    return stamp.get("inputs") == prebuilt_inputs() and all(os.path.isfile(os.path.join(PREBUILT, f)) for f in need)


def make_prebuilt(sdk, jdk):
    """platform/android/prebuilt from the SDK's tools (a PC with the Android SDK and a JDK)"""
    import gzip
    import json
    work = os.path.join(ROOT, "build", "android-prebuilt")
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(os.path.join(work, "classes"))
    os.makedirs(PREBUILT, exist_ok=True)
    bt = os.path.join(sdk, "build-tools", latest(os.path.join(sdk, "build-tools")))
    plat = os.path.join(sdk, "platforms", latest(os.path.join(sdk, "platforms")))
    ndk = os.path.join(sdk, "ndk", latest(os.path.join(sdk, "ndk")))
    host = latest(os.path.join(ndk, "toolchains", "llvm", "prebuilt"))
    android_jar = os.path.join(plat, "android.jar")
    env = dict(os.environ, JAVA_HOME=jdk, PATH=os.path.join(jdk, "bin") + os.pathsep + os.environ.get("PATH", ""))
    if not shutil.which("glslangValidator"):
        env["VKGLSL_CC"] = os.path.join(ndk, "shader-tools", host, "glslc" + (".exe" if WIN else ""))
    spv = os.path.join(work, "vkgl_spv.c")
    run([sys.executable, os.path.join(ROOT, "tools", "vkglsl.py"), "table", os.path.join(ROOT, "tools", "vkprogs"), spv], env=env)
    with open(spv, "rb") as f, gzip.GzipFile(os.path.join(PREBUILT, "vkgl_spv.c.gz"), "wb", 9, mtime=0) as g:
        g.write(f.read().replace(b"\r\n", b"\n"))
    classes = os.path.join(work, "classes")
    run([tool(os.path.join(jdk, "bin"), "javac"), "-source", "8", "-target", "8", "-nowarn", "-classpath", android_jar, "-d", classes,
         "platform/android/java/com/wmmt/port/MainActivity.java"], env=env)
    class_files = sorted(os.path.join(dp, f) for dp, _, fn in os.walk(classes) for f in fn if f.endswith(".class"))
    run([tool(bt, "d8"), "--release", "--min-api", str(API), "--lib", android_jar, "--output", work] + class_files, env=env)
    shutil.copyfile(os.path.join(work, "classes.dex"), os.path.join(PREBUILT, "classes.dex"))
    icon = os.path.join(work, "icon.png")
    run([sys.executable, os.path.join(ROOT, "tools", "dev", "placeholder_icon.py"), icon], env=env)
    res_zip = os.path.join(work, "res.zip")
    for pkg, label in PREBUILT_APPS.items():
        res = os.path.join(work, "res")
        shutil.rmtree(res, ignore_errors=True)
        icon_mipmaps(icon, res, EDITIONS.get(pkg))
        tv_banner(icon, label, res, EDITIONS.get(pkg))
        run([tool(bt, "aapt2"), "compile", "--dir", res, "-o", res_zip], env=env)
        manifest = app_manifest(pkg, label, work)
        run([tool(bt, "aapt2"), "link", "-o", os.path.join(PREBUILT, "res-%s.ap_" % pkg), "-I", android_jar, "--manifest", manifest,
             "--min-sdk-version", str(API), "--target-sdk-version", "33", "--version-code", VERSION_CODE, "--version-name", VERSION_NAME, res_zip], env=env)
    json.dump({"inputs": prebuilt_inputs(), "apps": PREBUILT_APPS, "version": VERSION_NAME}, open(os.path.join(PREBUILT, "stamp.json"), "w"), indent=1)
    say("made %s" % PREBUILT)


def app_manifest(pkg, label, work):
    """the manifest for another application id and name (a second build, Export, installs beside the first with a data folder of its own)"""
    manifest = os.path.join(ROOT, "platform", "android", "AndroidManifest.xml")
    text = open(manifest, encoding="utf-8").read()
    text = text.replace('package="com.wmmt.port"', 'package="%s"' % pkg).replace('android:name=".MainActivity"', 'android:name="com.wmmt.port.MainActivity"')
    text = re.sub(r'android:label="[^"]*"', 'android:label="%s"' % label, text)
    out = os.path.join(work, "AndroidManifest.xml")
    open(out, "w", encoding="utf-8").write(text)
    return out


PLATFORM_URL = "https://dl.google.com/android/repository/platform-34-ext7_r03.zip"  # the SDK's "platforms;android-34" (the same file for every host)
PLATFORM_SHA1 = "1f2e9478d6a7601425ceaa553311dc43191f103d"


def fetch_android_jar(dest):
    """Termux has no SDK: android.jar (the Android API for javac, d8 and aapt2) comes from Google's platform package, checked against its published checksum"""
    import hashlib
    import urllib.request
    say("downloading the Android platform 34 (63 MB; Google's Android SDK licence terms apply: https://developer.android.com/studio/terms) ...")
    try:
        data = urllib.request.urlopen(urllib.request.Request(PLATFORM_URL, headers={"User-Agent": "Super3DXPlus-build"}), timeout=120).read()
    except OSError as e:
        raise SystemExit("could not download the Android platform (%s): check the internet connection and run this again" % e)
    if hashlib.sha1(data).hexdigest() != PLATFORM_SHA1:
        raise SystemExit("the Android platform download is damaged (its checksum does not match): run this again")
    with zipfile.ZipFile(io.BytesIO(data)) as z:
        name = [n for n in z.namelist() if n.endswith("/android.jar")][0]
        os.makedirs(os.path.dirname(dest), exist_ok=True)
        with open(dest, "wb") as f:
            f.write(z.read(name))


# the launcher icon at each screen density (Android picks the one for the screen: a single small one is blurred on a phone's)
ICON_DENSITIES = (("mdpi", 48), ("hdpi", 72), ("xhdpi", 96), ("xxhdpi", 144), ("xxxhdpi", 192))


def icon_picture(path):
    """the picture for --icon, opened and cropped to a square from its middle (any PNG, JPG, WebP or BMP Pillow reads)"""
    from PIL import Image
    if not os.path.isfile(path):
        raise SystemExit("the icon picture %s does not exist" % path)
    try:
        im = Image.open(path)
        im.load()
    except Exception as e:
        raise SystemExit("the icon picture %s could not be read (%s): use a PNG, JPG or WebP" % (path, e))
    im = im.convert("RGBA")
    side = min(im.size)
    left, top = (im.width - side) // 2, (im.height - side) // 2
    return im.crop((left, top, left + side, top + side))


def edition_icon(path, edition=None):
    """icon_picture, with the edition's ribbon"""
    im = icon_picture(path)
    if edition:
        sys.path.insert(0, os.path.join(ROOT, "tools"))
        from edition_ribbon import ribbon
        im = ribbon(im, edition)
    return im


def icon_mipmaps(path, res, edition=None):
    """res/mipmap-<density>/icon.png from the picture"""
    from PIL import Image
    im = edition_icon(path, edition)
    for density, n in ICON_DENSITIES:
        d = os.path.join(res, "mipmap-" + density)
        os.makedirs(d, exist_ok=True)
        im.resize((n, n), Image.LANCZOS).save(os.path.join(d, "icon.png"), optimize=True)


# the library that writes a music pack's songs (src/toogg.c; Android has no Vorbis encoder that every phone has): Xiph's own releases, (file, SHA-256, the sources used)
XIPH = (("https://downloads.xiph.org/releases/ogg/libogg-1.3.5.tar.gz", "0eb4b4b9420a0f51db142ba3f9c64b333f826532dc0f48c6410ae51f4799b664",
         "src/bitwise.c src/framing.c"),
        ("https://downloads.xiph.org/releases/vorbis/libvorbis-1.3.7.tar.gz", "0e982409a9c3fc82ee06e08205b1355e5c6aa4c36bca58146ef399621b0ce5ab",
         "lib/mdct.c lib/smallft.c lib/block.c lib/envelope.c lib/window.c lib/lsp.c lib/lpc.c lib/analysis.c lib/synthesis.c lib/psy.c lib/info.c lib/floor1.c "
         "lib/floor0.c lib/res0.c lib/mapping0.c lib/registry.c lib/codebook.c lib/sharedbook.c lib/lookup.c lib/bitrate.c lib/vorbisenc.c"))


def vorbis():
    """(sources, compiler flags) of libogg and libvorbis, downloaded into .super3dx/xiph the first time"""
    import tarfile
    if ROOT not in sys.path:
        sys.path.insert(0, ROOT)
    from build import download
    home = os.path.join(ROOT, ".super3dx", "xiph")
    srcs, flags = [], []
    for url, sha, names in XIPH:
        name = url.rsplit("/", 1)[1]
        at = os.path.join(home, name[:-len(".tar.gz")])
        if not os.path.isdir(at):
            download(url, os.path.join(home, name), sha)
            shutil.rmtree(at + ".part", ignore_errors=True)
            with tarfile.open(os.path.join(home, name)) as t:
                for m in t:  # (the sources and headers alone, each by its plain path)
                    if m.isfile() and re.fullmatch(r"[\w.-]+(/[\w-]+)*/[\w-]+\.[ch]", m.name):
                        out = os.path.join(at + ".part", *m.name.split("/")[1:])
                        os.makedirs(os.path.dirname(out), exist_ok=True)
                        with open(out, "wb") as f:
                            f.write(t.extractfile(m).read())
            if "libogg" in name:  # (what its configure script writes)
                with open(os.path.join(at + ".part", "include", "ogg", "config_types.h"), "w") as f:
                    f.write("#include <stdint.h>\n" + "".join("typedef %sint%d_t ogg_%sint%d_t;\n" % (u, n, u, n) for n in (16, 32, 64) for u in ("", "u")))
            os.replace(at + ".part", at)
        rel = os.path.relpath(at, ROOT).replace(os.sep, "/")
        srcs += [rel + "/" + s for s in names.split()]
        flags += ["-I%s/include" % rel] + (["-I%s/lib" % rel] if "libvorbis" in name else [])
    return srcs, flags


# the Android ABIs: (NDK clang target, APK lib folder, CPU flags, system lib dir in Termux)
ABIS = {
    "arm64": ("aarch64-linux-android", "arm64-v8a", ["-mcpu=cortex-a73"], "/system/lib64"),
    # (Thumb-2 with NEON, the NDK's armeabi-v7a baseline)
    "armv7": ("armv7a-linux-androideabi", "armeabi-v7a", ["-march=armv7-a", "-mthumb", "-mfpu=neon", "-mfloat-abi=softfp"], "/system/lib"),
}


def tv_banner(icon_path, label, res, edition=None):
    """res/drawable-xhdpi/banner.png: the 320x180 Android TV launcher banner (the icon and the app's name on black)"""
    from PIL import Image, ImageDraw, ImageFont
    im = Image.new("RGB", (320, 180), (0, 0, 0))
    ic = edition_icon(icon_path, edition).resize((136, 136), Image.LANCZOS)
    im.paste(ic, (20, 22), ic)
    d = ImageDraw.Draw(im)
    words = label.split(" ", 1)
    room = 320 - 166 - 8  # (right of the icon)

    def font_at(size):
        for f in ("DejaVuSans-Bold.ttf", "/usr/share/fonts/TTF/DejaVuSans-Bold.ttf", "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf", "arialbd.ttf"):
            try:
                return ImageFont.truetype(f, size)
            except OSError:
                pass
        return None

    size, font = 24, font_at(24)
    while font and size > 10 and max(d.textlength(w, font=font) for w in words) > room:  # (the longest line fits beside the icon)
        size -= 1
        font = font_at(size)
    font = font or ImageFont.load_default()
    line_h = size + 6
    y0 = 90 - line_h * len(words) // 2
    for i, w in enumerate(words):
        d.text((166, y0 + line_h * i), w, fill=(255, 255, 255), font=font)
    out = os.path.join(res, "drawable-xhdpi")
    os.makedirs(out, exist_ok=True)
    im.save(os.path.join(out, "banner.png"), optimize=True)


def compile_native(clang, termux, work, gfx, gfx_libs, env, lite=False, abi="arm64", jobs=None):
    """libwmmt.so: the arcade physics (kept while its sources are unchanged) and the game, one object per source"""
    triple, lib_dir, cpu_flags, sys_lib = ABIS[abi]
    sys.path.insert(0, os.path.join(ROOT, "tools", "recomp"))
    import mkrcfn  # (src/phys/rc_fn.h: the physics functions the port overrides, found by name in phys_rc.c)
    mkrcfn.ensure(ROOT)
    phys_in = [f for f in (os.path.join(ROOT, "src", "phys", n) for n in ("phys_rc.c", "rc_runtime.h", "rc_fn.h")) if os.path.isfile(f)]
    phys_o = os.path.join(work, "obj", "phys_rc.o")
    shared_phys_o = os.path.join(ROOT, "build", "android" + ("" if abi == "arm64" else "-" + abi), "obj", "phys_rc.o")
    if lite and any(newer(f, phys_o) for f in phys_in) and os.path.isfile(shared_phys_o) and not any(newer(f, shared_phys_o) for f in phys_in):
        shutil.copy2(shared_phys_o, phys_o)
    if any(newer(f, phys_o) for f in phys_in):
        say("compiling the arcade physics (a minute or two)...")
        # (armv7: no auto-vectorizing of the physics. 32-bit NEON flushes float denormals to zero, scalar VFP does not: the
        # arcade's results stay bit-exact only on the scalar path. arm64's SIMD is IEEE, so it keeps its vectorizer.)
        phys_extra = ["-fno-vectorize", "-fno-slp-vectorize"] if abi == "armv7" else []
        run(clang + ["-O2", "-fPIC", "-ffp-contract=off", "-DRC_FPT=double", "-w"] + cpu_flags + phys_extra + ["-Isrc/phys", "-c", "src/phys/phys_rc.c", "-o", phys_o], env=env)
    say("compiling the game%s..." % (" (lite)" if lite else ""))
    so = os.path.join(work, "apk", "lib", lib_dir, "libwmmt.so")
    srcs = [s for s in NATIVE_SRCS if not (lite and s in ("src/ai.c", "src/dlc.c", "src/cardlc.c", "src/track.c", "src/collide.c", "src/cmapphys.c", "src/freecam.c", "src/camhit.c", "src/capture.c", "src/replay.c", "src/toogg.c", "src/music.c", "src/livery.c"))]
    ogg_srcs, ogg_flags = ([], []) if lite else vorbis()  # (Lite has no music packs)
    srcs += ogg_srcs
    srcs += [g for g in gfx if not g.startswith("-")]  # (vkgl.c and its SPIR-V table)
    extra_defs = ["-DFURA_LITE"] if lite else []
    cflags = clang + ["-O2", "-fPIC", "-ffp-contract=off", "-std=gnu99", "-Wall", "-Wno-unused-function", "-DRC_FPT=double", "-DWMMT_EGL"] + extra_defs + \
        [g for g in gfx if g.startswith("-")] + cpu_flags + ["-Isrc", "-Iplatform/android", "-Iplatform/sdl2", "-Ithird_party/stb"] + ogg_flags
    # one object per source, compiled in parallel and only when it or a header it includes (its .d file) changed
    obj_dir = os.path.join(work, "obj", "game")
    os.makedirs(obj_dir, exist_ok=True)
    key_file, key = os.path.join(obj_dir, "cflags.txt"), " ".join(str(c) for c in cflags)
    flags_changed = not os.path.isfile(key_file) or open(key_file, encoding="utf-8").read() != key
    objs, todo = [], []
    for s in srcs:
        o = os.path.join(obj_dir, s.replace("/", "_").replace("\\", "_") + ".o")
        objs.append(o)
        if flags_changed or obj_stale(os.path.join(ROOT, s), o):
            todo.append((s, o))
    say("compiling the game%s: %d of %d files..." % (" (lite)" if lite else "", len(todo), len(srcs)))
    if todo:
        from concurrent.futures import ThreadPoolExecutor
        from setupkit import counting
        def cc(job):
            s, o = job
            return s, subprocess.run([str(c) for c in cflags + ["-MMD", "-MF", o[:-2] + ".d", "-c", s, "-o", o]], cwd=ROOT, env=env)
        with ThreadPoolExecutor(max_workers=jobs or os.cpu_count() or 2) as ex:
            bad = [s for s, r in ex.map(counting(cc, len(todo)), todo) if r.returncode]
        if bad:
            raise SystemExit("compiling failed: %s\n  Its own message is just above." % ", ".join(bad))
        open(key_file, "w", encoding="utf-8").write(key)
    run(clang + ["-shared"] + objs + [phys_o, "-o", so,
         "-landroid"] + gfx_libs + ["-laaudio", "-llog"] + ([] if lite else [sys_lib + "/libmediandk.so" if termux else "-lmediandk"]) + [sys_lib + "/libz.so" if termux else "-lz", "-lm", "-Wl,-z,max-page-size=16384"], env=env)
    return so


def build_prebuilt(sdk, out_apk, pkg, embed, keystore, work, icon, lite=False, jobs=None):
    """the app from the ready-made parts (PREBUILT): clang for the game, Python for the rest"""
    import gzip
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import apkpack
    for f in ("src/phys/phys_rc.c", "src/phys/rc_addr.h", "src/cardb.h"):
        if not os.path.isfile(os.path.join(ROOT, f)):
            raise SystemExit("missing %s: run `python build.py gensrc <your game folder>` first (the generated sources)" % f)
    try:
        import cryptography  # noqa: F401
    except ImportError:
        raise SystemExit("the app is signed with Python's cryptography package: " +
                         ("pkg install python-cryptography" if TERMUX else "pip install cryptography"))
    env = dict(os.environ)
    if sdk:  # (a PC: the NDK's clang)
        ndk = os.path.join(sdk, "ndk", latest(os.path.join(sdk, "ndk")))
        host = latest(os.path.join(ndk, "toolchains", "llvm", "prebuilt"))
        clang = [tool(os.path.join(ndk, "toolchains", "llvm", "prebuilt", host, "bin"), "clang"), "--target=aarch64-linux-android%d" % API]
        termux = False
    else:
        clang = [tool(None, "clang"), "--target=aarch64-linux-android%d" % API, "-idirafter", "third_party/khronos"]
        termux = True
    for d in ("apk/lib/arm64-v8a", "obj"):
        os.makedirs(os.path.join(work, d), exist_ok=True)
    spv = os.path.join(work, "vkgl_spv.c")
    text = gzip.open(os.path.join(PREBUILT, "vkgl_spv.c.gz")).read()
    if not os.path.isfile(spv) or open(spv, "rb").read() != text:
        open(spv, "wb").write(text)
    gfx = ["-DWMMT_VK", "platform/android/vkgl.c", os.path.relpath(spv, ROOT)]
    so = compile_native(clang, termux, work, gfx, ["/system/lib64/libvulkan.so" if termux else "-lvulkan"], env, lite, "arm64", jobs)

    say("packing...")
    if not icon:
        icon = os.path.join(ROOT, "output", "data", "icon", "Icon-76@2x.png")
        icon = icon if os.path.isfile(icon) else None  # (the prebuilt resources already hold the plain placeholder)
    mips = {}
    if icon:
        from PIL import Image
        im = edition_icon(icon, EDITIONS.get(pkg))
        for density, n in ICON_DENSITIES:
            b = io.BytesIO()
            im.resize((n, n), Image.LANCZOS).save(b, "PNG", optimize=True)
            mips[density] = b.getvalue()
    base = os.path.join(work, "base.apk")
    with zipfile.ZipFile(os.path.join(PREBUILT, "res-%s.ap_" % pkg)) as zr, zipfile.ZipFile(base, "w") as z:
        for info in zr.infolist():
            m = re.match(r"res/mipmap-(\w+?)(-v\d+)?/icon\.png$", info.filename)
            data = mips.get(m.group(1)) if m else None
            tmp = os.path.join(work, "entry.tmp")
            open(tmp, "wb").write(data if data is not None else zr.read(info.filename))
            apkpack.add_aligned(z, tmp, info.filename, stored=info.compress_type == zipfile.ZIP_STORED)
            os.remove(tmp)
        apkpack.add_aligned(z, os.path.join(PREBUILT, "classes.dex"), "classes.dex", stored=False)
        apkpack.add_aligned(z, so, "lib/arm64-v8a/libwmmt.so", stored=True, align=apkpack.PAGE)
        if embed:
            say("putting the game's data inside (%s)..." % embed)
            n = 0
            for f, arc in embed_files(embed):
                apkpack.add_aligned(z, f, arc, stored=False, level=1)
                n += 1
                if n % 500 == 0:
                    say("  %d files..." % n)
    size = os.path.getsize(base)
    if size >= 4 * 1024 ** 3 - 1:
        raise SystemExit("the APK would be %.1f GB; Android's signature format allows under 4 GB" % (size / 1024 ** 3))
    keystore = keystore or os.path.join(ROOT, ".super3dx", "android", "debug.keystore")  # (the same key as the SDK path: updates install over)
    os.makedirs(os.path.dirname(os.path.abspath(out_apk)), exist_ok=True)
    say("signing...")
    apkpack.sign(base, out_apk, keystore, say=say, aligned=True)
    os.remove(base)
    say("built %s (%.0f MB)" % (out_apk, os.path.getsize(out_apk) / 1e6))
    return out_apk


# the arcade game's own data (the Japan and Export versions' data folders) that the port's converted data never has, by its path in the data folder:
# copied into a build's data folder by hand it doubled the APK past Android's 4 GB ("the APK would be 4.0 GB"), and the game does not read it.
# (The port's music is flat in sound/bgm, its sound effects at the top of sound/; the arcade's are in the folders below.)
ARCADE_ONLY = {"anime", "anime-cn", "anime-us", "audio.lua", "car", "car_height.lua", "car_light.lua", "car_list.lua", "car_list2.lua", "car_sample.lua",
               "changewheel", "characar", "clipplane", "config.lua", "config.lua.original", "coursearrow", "effect", "effect_config.lua", "fukuoka",
               "game_config.lua", "graphic", "hakone", "lua_common", "map_list.lua", "menu", "menu3d", "minimap", "movie", "movie-cn", "movie-us", "nagoya",
               "oosaka", "orvis.lua", "other_stage", "othercar", "otherlight", "shader", "sprite", "sprite-cn", "sprite-us", "stage_common",
               "stage_load_pre.lua", "system", "target", "test", "tokyo", "wheel", "wheel_list.lua",
               "sound/race_se", "sound/system_se", "sound/bgm/attract", "sound/bgm/maxi1", "sound/bgm/maxi2", "sound/bgm/maxi3", "sound/bgm/maxi3dx",
               "sound/bgm/maxi3plus", "sound/bgm/r", "sound/bgm/test", "carconfig/yt_DummyArgs.txt"}


def embed_files(embed):
    """(path, name in the APK) of the data folder's files that go inside the app: not the saves, the PC's movies and logs, or the arcade's own
    files copied into it (ARCADE_ONLY)"""
    skip_dirs = {"save", "save-run"}
    arcade = 0
    for dp, dn, fn in os.walk(embed):
        rel = os.path.relpath(dp, embed).replace(os.sep, "/")
        at = lambda name: name if rel == "." else rel + "/" + name
        for d in [d for d in dn if at(d) in ARCADE_ONLY]:
            arcade += sum(len(f) for _, _, f in os.walk(os.path.join(dp, d)))
        dn[:] = sorted(d for d in dn if d not in skip_dirs and at(d) not in ARCADE_ONLY)
        if rel == ".":  # a game run without --save leaves its save and log here: never ship them
            dn[:] = [d for d in dn if d not in ("ghosts", "records")]
            fn = [f for f in fn if not f.startswith("garage") and f not in ("slot", "option", "online", "timezone", "look.txt", "log.txt", "mini.json", "build-info.json")]  # (build-info: this computer's folders)
        for f in sorted(fn):
            if at(f) in ARCADE_ONLY:
                arcade += 1
                continue
            if f.endswith((".wmv", ".log", ".part")):
                continue
            # Android uses bgm.c (.ogg) rather than MediaPlayer (.m4a); skip duplicate .m4a when .ogg exists
            if f.endswith(".m4a") and os.path.isfile(os.path.join(dp, f[:-4] + ".ogg")):
                continue
            full = os.path.join(dp, f)
            for name, why in leftovers.of_files([(full, at(f))]):
                raise SystemExit("not packed: %s in %s (%s)" % (name, embed, why))
            yield full, "assets/wmmt/" + at(f)
    if arcade:
        say("  left out %d files of the arcade game's own that are in %s (the game does not use them: they can be deleted)" % (arcade, embed))


def data_zip(data, out):
    """the data folder as a zip the app built without it imports (MainActivity.importData): the files an APK would carry"""
    n = 0
    with zipfile.ZipFile(out + ".part", "w") as z:
        for full, arc in embed_files(data):
            with open(full, "rb") as f:  # WPZ1 (Mini's packs), music and videos are compressed already; plain packs shrink a lot
                packed = f.read(4) == b"WPZ1" or full.endswith((".ogg", ".mp4"))
            z.write(full, arc[len("assets/wmmt/"):], zipfile.ZIP_STORED if packed else zipfile.ZIP_DEFLATED, compresslevel=1)
            n += 1
    os.replace(out + ".part", out)
    say("data zip %s: %d files, %.0f MB" % (out, n, os.path.getsize(out) / 1e6))


def build(sdk, jdk, out_apk, pkg=None, label=None, embed=None, vulkan=True, keystore=None, work=None, jobs=None, android_jar=None, icon=None, lite=False, abi="arm64",
          prebuilt=None):
    if abi not in ABIS:
        raise SystemExit("unknown --abi %s (arm64 or armv7)" % abi)
    pkg = pkg or ("com.furahan.fura3dxplus.lite" if lite else "com.furahan.fura3dxplus")
    label = label or ("Fura3DXPlus Lite" if lite else "Fura3DXPlus")
    triple, lib_dir, cpu_flags, sys_lib = ABIS[abi]
    if abi == "armv7" and vulkan:
        say("armv7: OpenGL ES (the 32-bit build has no Vulkan path)")
        vulkan = False
    work = work or os.path.join(ROOT, "build", ("android-lite" if lite else "android") + ("" if abi == "arm64" else "-" + abi))
    if icon:
        icon_picture(icon)  # (a picture that will not do: said now, not after the compile)
        say("app icon: " + icon)
    if prebuilt is None:  # (on the phone, whenever they fit; on a PC when asked for)
        prebuilt = TERMUX and not sdk
    if prebuilt and not prebuilt_ok(pkg, label, vulkan):
        if TERMUX and not sdk and not (shutil.which("aapt2") and shutil.which("d8")):
            raise SystemExit("this app (%s, %s) needs the Android tools: the ready-made parts are for %s only.\n"
                             "  Use one of those, or run: pkg install aapt2 apksigner d8 openjdk-17 shaderc" %
                             (pkg, label, " / ".join("--pkg %s" % k for k in PREBUILT_APPS)))
        say("(the ready-made Android parts do not fit this build: made with the Android tools)")
        prebuilt = False
    if prebuilt:
        return build_prebuilt(sdk, out_apk, pkg, embed, keystore, work, icon, lite, jobs)
    if TERMUX and not sdk:  # (the tools came with `pkg install`: no SDK folder, no NDK; the platform's android.jar is a download)
        bt = plat = ndk = host = llvm = None
        android_jar = android_jar or os.environ.get("ANDROID_JAR") or os.path.join(ROOT, ".super3dx", "android", "android.jar")
        if not os.path.isfile(android_jar):
            fetch_android_jar(android_jar)
    else:
        bt = os.path.join(sdk, "build-tools", latest(os.path.join(sdk, "build-tools")))
        plat = os.path.join(sdk, "platforms", latest(os.path.join(sdk, "platforms")))
        ndk = os.path.join(sdk, "ndk", latest(os.path.join(sdk, "ndk")))
        host = latest(os.path.join(ndk, "toolchains", "llvm", "prebuilt"))
        llvm = os.path.join(ndk, "toolchains", "llvm", "prebuilt", host, "bin")
        if vkey(os.path.basename(bt)) < [35]:
            raise SystemExit("build-tools %s is too old: zipalign -P needs 35 or newer" % os.path.basename(bt))
        android_jar = os.path.join(plat, "android.jar")
    for f in ("src/phys/phys_rc.c", "src/phys/rc_addr.h", "src/cardb.h"):
        if not os.path.isfile(os.path.join(ROOT, f)):
            raise SystemExit("missing %s: run `python build.py gensrc <your game folder>` first (the generated sources)" % f)
    env = dict(os.environ, JAVA_HOME=jdk, PATH=os.path.join(jdk, "bin") + os.pathsep + os.environ.get("PATH", ""))
    clang = [tool(llvm, "clang"), "--target=%s%d" % (triple, API)]
    if ndk is None:  # (Termux's sysroot has no GLES2 or EGL headers: the Khronos ones in third_party are looked at last)
        clang += ["-idirafter", "third_party/khronos"]

    shutil.rmtree(os.path.join(work, "apk"), ignore_errors=True)
    shutil.rmtree(os.path.join(work, "classes"), ignore_errors=True)
    for d in ("apk/lib/" + lib_dir, "classes", "obj", "res"):
        os.makedirs(os.path.join(work, d), exist_ok=True)

    gfx, gfx_libs = [], ["-lEGL", "-lGLESv2"]
    if vulkan:  # the programs' SPIR-V (tools/vkglsl.py) from their sources, by glslangValidator or the NDK's glslc
        spv = os.path.join(work, "vkgl_spv.c")
        glslc = shutil.which("glslc") if ndk is None else os.path.join(ndk, "shader-tools", host, "glslc" + (".exe" if WIN else ""))
        if not shutil.which("glslangValidator") and glslc and os.path.isfile(glslc):
            env["VKGLSL_CC"] = glslc
        newest = max([os.path.getmtime(f) for f in glob.glob(os.path.join(ROOT, "tools", "vkprogs", "*"))] + [os.path.getmtime(os.path.join(ROOT, "tools", "vkglsl.py"))])
        if not os.path.exists(spv) or os.path.getmtime(spv) < newest:
            say("the programs to SPIR-V...")
            run([sys.executable, os.path.join(ROOT, "tools", "vkglsl.py"), "table", os.path.join(ROOT, "tools", "vkprogs"), spv], env=env)
        gfx = ["-DWMMT_VK", "platform/android/vkgl.c", os.path.relpath(spv, ROOT)]
        gfx_libs = [sys_lib + "/libvulkan.so" if ndk is None else "-lvulkan"]  # (Termux's own libvulkan is another loader, with another soname)

    so = compile_native(clang, ndk is None, work, gfx, gfx_libs, env, lite, abi, jobs)

    say("the Java side...")
    classes = os.path.join(work, "classes")
    run([tool(os.path.join(jdk, "bin"), "javac"), "-source", "8", "-target", "8", "-nowarn", "-classpath", android_jar, "-d", classes,
         "platform/android/java/com/wmmt/port/MainActivity.java"], env=env)
    class_files = [os.path.join(dp, f) for dp, _, fn in os.walk(classes) for f in fn if f.endswith(".class")]
    run([tool(bt, "d8"), "--min-api", str(API), "--lib", android_jar, "--output", os.path.join(work, "apk")] + class_files, env=env)

    # the app's icon: --icon's picture, else custom Switch icon, else tracked trademark-free FDX icon, else placeholder
    if not icon:
        for cand in (os.path.join(ROOT, "output", "switch", "custom_icon.jpg"),
                     os.path.join(ROOT, "platform", "switch", "icon.jpg"),
                     os.path.join(ROOT, "data", "icon", "Icon-76@2x.png")):
            if os.path.isfile(cand):
                icon = cand
                break
        if not icon:
            icon = os.path.join(work, "placeholder_icon.png")
            os.makedirs(os.path.dirname(icon), exist_ok=True)
            run([sys.executable, os.path.join(ROOT, "tools", "dev", "placeholder_icon.py"), icon], env=env)
    shutil.rmtree(os.path.join(work, "res"), ignore_errors=True)  # (an earlier build's icons)
    icon_mipmaps(icon, os.path.join(work, "res"), EDITIONS.get(pkg))
    tv_banner(icon, label, os.path.join(work, "res"), EDITIONS.get(pkg))
    res_zip = os.path.join(work, "res.zip")
    run([tool(bt, "aapt2"), "compile", "--dir", os.path.join(work, "res"), "-o", res_zip], env=env)
    manifest = app_manifest(pkg, label, work)
    base = os.path.join(work, "base.apk")
    run([tool(bt, "aapt2"), "link", "-o", base, "-I", android_jar, "--manifest", manifest, "--min-sdk-version", str(API), "--target-sdk-version", "33",
         "--version-code", VERSION_CODE, "--version-name", VERSION_NAME, res_zip], env=env)

    say("packing...")
    with zipfile.ZipFile(base, "a") as z:  # (the library stored, not deflated: it is mapped from the apk as it is, page-aligned by zipalign)
        z.write(os.path.join(work, "apk", "classes.dex"), "classes.dex", zipfile.ZIP_DEFLATED)
        z.write(so, "lib/%s/libwmmt.so" % lib_dir, zipfile.ZIP_STORED)
        if embed:
            say("putting the game's data inside (%s)..." % embed)
            n = 0
            for full, arc in embed_files(embed):
                z.write(full, arc, zipfile.ZIP_DEFLATED, compresslevel=1)
                n += 1
                if n % 500 == 0:
                    say("  %d files..." % n)
    size = os.path.getsize(base)
    if size >= 4 * 1024 ** 3 - 1:
        raise SystemExit("the APK would be %.1f GB; Android's signature format allows under 4 GB" % (size / 1024 ** 3))
    aligned = os.path.join(work, "aligned.apk")
    if os.path.exists(aligned):
        os.remove(aligned)
    if bt is None:  # (no zipalign in Termux: apksigner 35 and later page-aligns the libraries itself when it signs)
        shutil.copyfile(base, aligned)
    else:
        # (a scanner or a slow drive can hold the file for a moment: "Unable to open base.apk as zip archive: No error", issue 44; tried again, and then the way Termux does it)
        for attempt in range(3):
            if subprocess.run([tool(bt, "zipalign"), "-f", "-P", "16", "4", base, aligned], cwd=ROOT, env=env).returncode == 0:
                break
            if attempt < 2:
                say("zipalign could not open the file, trying again in a few seconds...")
                time.sleep(4 * (attempt + 1))
        else:
            say("zipalign did not work: apksigner page-aligns the libraries itself when it signs (build-tools 35)")
            shutil.copyfile(base, aligned)
    keystore = keystore or os.path.join(ROOT, ".super3dx", "android", "debug.keystore")
    if not os.path.isfile(keystore):
        os.makedirs(os.path.dirname(keystore), exist_ok=True)
        run([tool(os.path.join(jdk, "bin"), "keytool"), "-genkeypair", "-keystore", keystore, "-storepass", STORE_PASS, "-keypass", STORE_PASS, "-alias", "super3dx",
             "-keyalg", "RSA", "-keysize", "2048", "-validity", "10000", "-dname", "CN=Super3DX debug"], env=env)
    os.makedirs(os.path.dirname(os.path.abspath(out_apk)), exist_ok=True)
    run([tool(bt, "apksigner"), "sign", "--v4-signing-enabled", "false", "--ks", keystore, "--ks-pass", "pass:" + STORE_PASS, "--key-pass", "pass:" + STORE_PASS, "--out", out_apk, aligned], env=env)
    say("built %s (%.0f MB)" % (out_apk, os.path.getsize(out_apk) / 1e6))
    return out_apk


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--sdk", default=os.environ.get("ANDROID_HOME"))
    ap.add_argument("--jdk", default=os.environ.get("JAVA_HOME"))
    ap.add_argument("--out", required=True)
    ap.add_argument("--pkg")
    ap.add_argument("--label")
    ap.add_argument("--embed")
    ap.add_argument("--data-zip", metavar="DATA_DIR", help="only write DATA_DIR as the zip --out, for an app built without the data")
    ap.add_argument("--novk", action="store_true")
    ap.add_argument("--keystore")
    ap.add_argument("--icon", help="a picture for the app's icon (PNG, JPG or WebP; cropped to a square from its middle). Without it: a plain placeholder")
    ap.add_argument("--android-jar", help="Termux only: the Android platform's android.jar (downloaded to .super3dx/android/ when not given)")
    ap.add_argument("--lite", action="store_true", help="build Fura3DXPlus Lite (100%% vanilla Super3DX+ + platform/net fixes)")
    ap.add_argument("--abi", choices=sorted(ABIS), default="arm64", help="arm64 (default) or armv7 (32-bit phones, Android TV boxes; OpenGL ES)")
    ap.add_argument("--prebuilt", action="store_true", help="use the ready-made parts (platform/android/prebuilt) on a PC too: only the NDK is needed")
    ap.add_argument("--make-prebuilt", action="store_true", help="remake platform/android/prebuilt (a PC with the SDK and a JDK)")
    ap.add_argument("--vorbis", action="store_true", help="fetch the Vorbis library and say its sources and flags (for build.sh)")
    if "--make-prebuilt" in sys.argv or "--vorbis" in sys.argv:
        sys.argv.append("--out=-")
    a = ap.parse_args()
    if a.vorbis:
        return print(" ".join(sum(vorbis(), [])))
    if a.make_prebuilt:
        return make_prebuilt(a.sdk, a.jdk)
    if a.data_zip:
        return data_zip(a.data_zip, a.out)
    if a.prebuilt:
        return build(a.sdk, a.jdk, a.out, a.pkg, a.label, a.embed, not a.novk, a.keystore, icon=a.icon, lite=a.lite, abi=a.abi, prebuilt=True)
    if TERMUX and not a.jdk:
        a.jdk = os.environ.get("JAVA_HOME") or os.path.join(os.environ["PREFIX"], "lib", "jvm", "java-17-openjdk")
    if not a.jdk or (not a.sdk and not TERMUX):
        raise SystemExit("give --sdk (or set ANDROID_HOME) and --jdk (or set JAVA_HOME)")
    build(a.sdk, a.jdk, a.out, a.pkg, a.label, a.embed, not a.novk, a.keystore, android_jar=a.android_jar, icon=a.icon, lite=a.lite, abi=a.abi)


if __name__ == "__main__":
    main()
