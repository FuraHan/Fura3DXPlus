"""The setup's update from a GitHub release (tools/updater.py), with small archives and an answer like GitHub's. Run: python3 tools/test/updater_test.py"""
import os
import shutil
import sys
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
    return dict({"setup.py": "new", "build.py": "new", "src/a.c": "a2", updater.VERSION_FILE: '[package]\nversion = "%s"\n' % version, updater.WIN_APP: "app" + version}, **more)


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


def archive(name, d):
    p = os.path.join(T, name)
    with zipfile.ZipFile(p, "w") as z:
        for rel, text in d.items():
            i = zipfile.ZipInfo("Top/" + rel)
            i.external_attr = (0o100755 if rel == "setup.sh" else 0o100644) << 16
            z.writestr(i, text)
    return p


def answer(tag):
    return lambda url: {"tag_name": tag, "assets": [], "zipball_url": os.path.join(T, tag)}


def update(version):
    rel = updater.newest(ROOT, answer("v" + version))
    return rel and updater.install(ROOT, rel, said.append, lambda url, dest: os.path.isfile(url) and bool(shutil.copyfile(url, dest)))


try:
    mine = {"src/a.c": "a1, changed by me", "src/old.c": "old", "src/mine.c": "mine", "output/data/menu.bin": "data", "output/save/s": "save", "build/x": "x"}
    old = files("1.7.9", **{"src/old.c": "old", "output/save/s": "bad", "../out": "bad"})
    new = files("1.7.10", **{"output/save/s": "bad", "../out": "bad", "new/b": "b", "setup.sh": "sh"})
    for old_there in (True, False):  # (the installed version's archive: without it nothing is taken away)
        shutil.rmtree(T)
        put(ROOT, dict(files("1.7.9"), **mine))
        put(T, {"out": "outside", "v1.7.12": "not a zip"})
        archive("v1.7.10", new)
        archive("v1.7.11", {"setup.py": "x"})
        archive("v1.7.13", files("1.7.10"))
        archive("v1.7.14", files("1.7.14"))
        if old_there:
            archive("v1.7.9", old)

        assert updater.newest(ROOT, answer("v1.7.9")) is None and updater.newest(ROOT, answer("v1.7.8")) is None  # not older, not the same
        assert updater.newest(ROOT, answer("test-3")) is None and updater.newest(ROOT, lambda u: None) is None and updater.newest(ROOT, lambda u: {"message": "limit"}) is None
        for bad in ("1.7.11", "1.7.12", "1.7.13", "1.7.99"):  # not a setup, no zip, another version, no download
            assert update(bad) is False and "Nothing was changed" in said[-1] and got("src/a.c") == mine["src/a.c"] and got("src/old.c") == "old", bad

        assert update("1.7.10") is True, said
        assert updater.here(ROOT) == "1.7.10" and got("src/a.c") == "a2" and got("new/b") == "b" and got(updater.WIN_APP) == "app1.7.10"
        assert got("src/old.c") == (None if old_there else "old") and got("src/mine.c") == "mine"  # what the old version brought and the new one lacks goes; a file of one's own stays
        assert got("output/data/menu.bin") == "data" and got("output/save/s") == "save" and open(os.path.join(T, "out")).read() == "outside"
        bak = os.path.join("build", "update-backup", os.listdir(os.path.join(ROOT, "build", "update-backup"))[0])
        assert got(bak + "/src/a.c") == mine["src/a.c"] and got(bak + "/src/old.c") == ("old" if old_there else None)
        assert os.listdir(os.path.join(ROOT, ".super3dx")) == [] and updater.newest(ROOT, answer("v1.7.10")) is None
        assert os.name == "nt" or os.access(os.path.join(ROOT, "setup.sh"), os.X_OK)
        assert update("1.7.14") is True and got("new/b") is None and got("setup.sh") is None and got("src/mine.c") == "mine"  # (this time from its own list)
    print("the update from a release: all good")
finally:
    shutil.rmtree(T, ignore_errors=True)
