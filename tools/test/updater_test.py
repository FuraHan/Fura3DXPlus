"""The setup's update from a GitHub release (tools/updater.py), with small packages and an answer like GitHub's. Run: python3 tools/test/updater_test.py"""
import hashlib
import io
import os
import platform
import shutil
import sys
import tarfile
import tempfile
import zipfile

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import updater  # noqa: E402

T = tempfile.mkdtemp(prefix="fura-update-")
ROOT = os.path.join(T, "setup")
said = []
os.environ.pop("SUPER3DX_NO_UPDATE", None)
os.environ.pop("FURA_RELEASES", None)


def files(version, **more):
    return dict({"setup.py": "new", "build.py": "new", "src/a.c": "a2", updater.VERSION_FILE: '[package]\nversion = "%s"\n' % version, updater.APP: "app" + version}, **more)


def put(root, d):
    for rel, text in d.items():
        os.makedirs(os.path.dirname(os.path.join(root, rel)), exist_ok=True)
        with open(os.path.join(root, rel), "w") as f:
            f.write(text)


def got(rel):
    try:
        return open(os.path.join(ROOT, rel)).read()
    except OSError:
        return None


def package(name, d):
    p = os.path.join(T, name)
    if name.endswith(".zip"):
        with zipfile.ZipFile(p, "w") as z:
            for rel, text in d.items():
                z.writestr("Top/" + rel, text)
    else:
        with tarfile.open(p, "w:gz") as t:
            for rel, text in d.items():
                i = tarfile.TarInfo("Top/" + rel)
                i.size, i.mode = len(text), 0o755 if rel == updater.APP else 0o644
                t.addfile(i, io.BytesIO(text.encode()))
            i = tarfile.TarInfo("Top/link")
            i.type, i.linkname = tarfile.SYMTYPE, "/etc/passwd"
            t.addfile(i)
    return p


def answer(tag, path, sha=None):
    a = {"name": os.path.basename(path), "browser_download_url": path, "digest": "sha256:" + (sha or hashlib.sha256(open(path, "rb").read()).hexdigest())}
    return lambda url: {"tag_name": tag, "assets": [{"name": "notes.md"}, a]}


def update(version, path, sha=None):
    rel = updater.newest(ROOT, answer("v" + version, path, sha))
    return rel and updater.install(ROOT, rel, said.append, lambda url, dest: bool(shutil.copyfile(url, dest)))


try:
    for system, end in (("Linux", "-linux-x64.tar.gz"), ("Windows", "-windows-x64.zip"), ("Darwin", "-macos-universal.tar.gz")):
        platform.system, platform.machine = lambda: system, lambda: "x86_64"
        shutil.rmtree(ROOT, ignore_errors=True)
        mine = {"src/a.c": "a1, changed by me", "src/old.c": "old", "src/mine.c": "mine", "output/data/menu.bin": "data", "output/save/s": "save", "build/x": "x"}
        put(ROOT, dict(files("1.7.9"), **mine, **{"package-files.txt": "setup.py\nsrc/a.c\nsrc/old.c\noutput/save/s\n../out\n"}))
        put(T, {"out": "outside"})
        good = package("P-v1.7.10" + end, files("1.7.10", **{"package-files.txt": "setup.py\nsrc/a.c\n", "output/save/s": "bad", "../out": "bad", "new/b": "b"}))

        assert updater.newest(ROOT, answer("v1.7.9", good)) is None and updater.newest(ROOT, answer("v1.7.8", good)) is None  # not older, not the same
        assert updater.newest(ROOT, answer("test-3", good)) is None and updater.newest(ROOT, lambda u: None) is None and updater.newest(ROOT, lambda u: {"message": "limit"}) is None
        for bad in (lambda: update("1.7.10", good, "0" * 64), lambda: update("1.7.11", good), lambda: update("1.7.10", package("B" + end, {"setup.py": "x"}))):
            assert bad() is False and "Nothing was changed" in said[-1] and got("src/a.c") == mine["src/a.c"] and got("src/old.c") == "old"

        assert update("1.7.10", good) is True, said
        assert updater.here(ROOT) == "1.7.10" and got("src/a.c") == "a2" and got("new/b") == "b" and got(updater.APP) == "app1.7.10"
        assert got("src/old.c") is None and got("src/mine.c") == "mine"  # what the old package brought and the new one lacks goes; a file of one's own stays
        assert got("output/data/menu.bin") == "data" and got("output/save/s") == "save" and open(os.path.join(T, "out")).read() == "outside" and not os.path.lexists(os.path.join(ROOT, "link"))
        bak = os.path.join("build", "update-backup", os.listdir(os.path.join(ROOT, "build", "update-backup"))[0])
        assert got(bak + "/src/a.c") == mine["src/a.c"] and got(bak + "/src/old.c") == "old"
        assert os.listdir(os.path.join(ROOT, ".super3dx")) == [] and updater.newest(ROOT, answer("v1.7.10", good)) is None
        assert end.endswith("zip") or os.access(os.path.join(ROOT, updater.APP), os.X_OK)
    print("the update from a release: all good")
finally:
    shutil.rmtree(T, ignore_errors=True)
