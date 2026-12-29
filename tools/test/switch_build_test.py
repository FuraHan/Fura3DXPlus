"""The Switch build without make (platform/switch/build_switch.py) runs what the Makefile would, and the setup offers it to a beginner's Windows PC.
The comparison needs make, devkitPro and the converted data; without them only the reading of the Makefile is checked. Run: python3 tools/test/switch_build_test.py"""
import io
import os
import shutil
import subprocess
import sys
import tarfile
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path[:0] = [ROOT, os.path.join(ROOT, "tools"), os.path.join(ROOT, "platform", "switch")]
import setup  # noqa: E402
import build_switch as S  # noqa: E402

# what it reads out of the Makefile
for lite in (False, True):
    p = S.plan("/a folder/dkp", lite)
    names = [os.path.basename(c) for c in p["srcs"]]
    assert {"app.c", "phys_rc.c", "main_switch.c", "dkgl.c"} <= set(names) and not {"main_sdl.c", "net_stub.c"} & set(names)
    assert ("ai.c" in names) is not lite and ("-DFURA_LITE" in p["cflags"]) is lite
    assert "-lnx" in p["libs"] and "-specs=/a folder/dkp/libnx/switch.specs" in p["ldflags"] and "$(" not in str(p)

# the same as make
dkp = S.find_dkp()
if dkp and shutil.which("make") and all(os.path.isfile(os.path.join(ROOT, f)) for f in S.GENERATED + ["src/halodb.h"]):
    for lite in (False, True):
        out = subprocess.run(["make", "-n", "-B", "-C", S.SWITCH_DIR, "FURA_LITE=%d" % lite], capture_output=True, text=True, env=S.tool_env(dkp)).stdout
        lines = [ln.split() for ln in out.splitlines() if ln.startswith(("aarch64-none-elf-gcc -", "aarch64-none-elf-g++ -"))]
        real = lambda w: w[:2] + os.path.realpath(w[2:]) if w[:2] in ("-I", "-L") else os.path.realpath(w) if w[:1] == "/" else w  # noqa: E731
        cc, ld = [ln for ln in lines if "-c" in ln], [ln for ln in lines if "-c" not in ln and any(w.endswith(".elf") for w in ln)]
        p = S.plan(dkp, lite)
        assert [os.path.realpath(w) for ln in cc for w in ln if w.endswith(".c")] and len(ld) == 1, "make said nothing"
        assert {os.path.basename(w) for ln in cc for w in ln if w.endswith(".c")} == {os.path.basename(c) for c in p["srcs"]}
        flags = [real(w) for w in cc[0][cc[0].index("-g"):cc[0].index("-c")]]
        mine = [real(w) for w in p["cflags"]]
        sdl = subprocess.run([os.path.join(dkp, "portlibs", "switch", "bin", "sdl2-config"), "--cflags"], capture_output=True, text=True).stdout.split()
        extra = {w for w in flags if w not in mine} - {real(w) for w in sdl}  # (sdl2-config names folders that are in the list anyway)
        assert not [w for w in mine if w not in flags] and all(w.startswith("-I") and "/build" in w for w in extra), extra
        codegen = lambda ws: list(dict.fromkeys(w for w in ws if w[:2] in ("-O", "-m", "-f")))  # noqa: E731
        assert codegen(mine) == codegen(flags)
        link = [real(w) for w in ld[0]]
        assert [w for w in link if w[:2] in ("-l", "-L")] == [real(w) for w in p["libs"]]
        assert not [w for w in p["ldflags"] if w not in ld[0]], p["ldflags"]
        assert [w for w in ld[0] if w.endswith(".o")] == [os.path.splitext(os.path.basename(c))[0] + ".o" for c in p["srcs"]]
    print("as make: yes")
else:
    print("as make: not compared (no make, devkitPro or converted data)")

# a package as Windows unpacks it: hard links become files, and nothing is written outside opt/
T = tempfile.mkdtemp(prefix="fura-dkp-")
try:
    pkg = os.path.join(T, "p.tar.xz")
    with tarfile.open(pkg, "w:xz") as t:
        for name, link in ((".PKGINFO", None), ("opt/devkitpro/bin/as.exe", None), ("opt/devkitpro/other/as.exe", "opt/devkitpro/bin/as.exe")):
            m = tarfile.TarInfo(name)
            if link:
                m.type, m.linkname = tarfile.LNKTYPE, link
            m.size = 0 if link else 3
            t.addfile(m, None if link else io.BytesIO(b"exe"))
    S.WINDOWS, was = True, S.WINDOWS
    os.makedirs(os.path.join(T, "to", "opt", "devkitpro", "other"))
    S.extract_pkg(pkg, os.path.join(T, "to"))
    S.WINDOWS = was
    assert os.listdir(os.path.join(T, "to")) == ["opt"] and open(os.path.join(T, "to", "opt", "devkitpro", "other", "as.exe")).read() == "exe"

    # the setup on a Windows PC without anything: one row, and the setup gets it
    setup.host_platform = lambda: "windows"
    S.HOST, S.LOCAL_DKP = ("Windows", "AMD64"), os.path.join(T, "none")
    S.find_dkp = lambda: None
    row, = setup.tool_status("switch")
    assert (row["name"], row["state"], row["cmd"]) == ("devkitPro", "fetch", "") and row["get"] and "pacman" not in row["note"]
    S.HOST = ("Windows", "x86")
    row, = setup.tool_status("switch")
    assert row["state"] == "missing" and "64-bit" in row["note"]
    S.find_dkp = lambda: T
    assert setup.tool_status("switch")[0]["state"] == "found"
finally:
    shutil.rmtree(T, ignore_errors=True)
print("Switch build without make: all good")
