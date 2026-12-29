"""Takes an earlier build's converted data into output/data/, so that nobody converts the game twice (setup.py --mode adopt).

It accepts what a Fura3DXPlus or Super3DX+ build can look like: its folder, the data folder itself, a folder with one of those inside, or the
zip of the data that the Android app imports. The files are copied: the earlier build stays as it was and keeps working. Its saves, mods and
DLC come along where this folder has none yet."""
import json
import os
import shutil
import sys
import time
import zipfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from setupkit import gui_bar, say  # noqa: E402

PHYS = {0x36147C22: "Export", 0x23FA0F6D: "Japan"}  # (phys.img's hash for each version: car_data_stock() in src/car.c)
MAIN = {"Export": "aac96862372ee774a14096792fc40c13", "Japan": "22b9bbcc5a0cefd42a4e83b2dd892c98"}
NEED = ("menu.bin", "phys.img", "tokyo.wpk")
SKIP = ("save", "save-run", "ghosts", "records")  # (a game run without --save leaves its saves in its data folder)
SPARE = 1 << 30


class Refused(Exception):
    """why this cannot be taken, in words for the player"""


def _info(folder):
    try:
        with open(os.path.join(folder, "build-info.json"), encoding="utf-8") as f:
            i = json.load(f)
        return i if isinstance(i, dict) else None
    except (OSError, ValueError):
        return None


def data_in(path):
    """the converted data folder that `path` is or holds, or None"""
    def is_data(d):
        return all(os.path.isfile(os.path.join(d, f)) for f in NEED)

    here = [path] + [os.path.join(path, s) for s in ("data", os.path.join("output", "data"), os.path.join("Fura3DXPlus", "data"))]
    try:
        below = sorted(e.path for e in os.scandir(path) if e.is_dir() and not e.name.startswith("."))
    except OSError:
        below = []
    found = [os.path.abspath(d) for d in here + below + [os.path.join(b, s) for b in below for s in ("data", os.path.join("output", "data"), os.path.join("Fura3DXPlus", "data"))]
             if is_data(d)]
    # (a finished build first: a source folder's own data/ is where the converter works, maybe not whole)
    return next((d for d in found if _info(d) or _info(os.path.dirname(d))), found[0] if found else None)


def region_of(phys):
    """the version phys.img (its bytes) was made from, or None"""
    x = 2166136261
    for b in phys:
        x = ((x ^ b) * 16777619) & 0xFFFFFFFF
    return PHYS.get(x)


class Source:
    """the data found at `path`: its files (name -> size), and how to read them"""

    def __init__(self, path):
        path = os.path.abspath(os.path.expanduser(path))
        self.zip = self.folder = self.info = None
        if os.path.isfile(path):
            try:
                self.zip = zipfile.ZipFile(path)
            except (zipfile.BadZipFile, OSError):
                raise Refused("This file is not a zip the setup can read. Choose the folder of an earlier build, or its data zip.")
            names = {i.filename: i for i in self.zip.infolist() if not i.is_dir()}
            tops = sorted((n[:-len("menu.bin")] for n in names if n == "menu.bin" or n.endswith("/menu.bin")), key=len)
            top = next((t for t in tops if all(t + f in names for f in NEED)), None)
            if top is None:
                raise Refused("There is no converted game data in this zip.")
            self.files = {n[len(top):]: i.file_size for n, i in names.items() if n.startswith(top)}
            self.top = top
            for n in self.files:
                if ".." in n.split("/") or n.startswith("/") or "\\" in n or ":" in n:
                    raise Refused("This zip has a file with a name that leads out of its folder. It was not opened.")
            if "build-info.json" in self.files:
                try:
                    self.info = json.loads(self.read("build-info.json"))
                except ValueError:
                    pass
        else:
            self.folder = data_in(path)
            if not self.folder:
                raise Refused("There is no converted game data in this folder. Choose the folder of an earlier build: it has a folder `data` with "
                              "`menu.bin` in it. (The arcade game itself goes in the field above.)")
            self.files = {}
            for dp, dn, fn in os.walk(self.folder):
                rel = os.path.relpath(dp, self.folder).replace(os.sep, "/")
                for f in fn:
                    self.files[f if rel == "." else rel + "/" + f] = os.path.getsize(os.path.join(dp, f))
            self.info = _info(self.folder) or _info(os.path.dirname(self.folder))
        self.files = {n: s for n, s in self.files.items() if n.split("/")[0] not in SKIP and not n.endswith((".log", ".part"))
                      and not n.startswith(("garage", "log.txt"))}
        self.info = self.info if isinstance(self.info, dict) else None
        self.size = sum(self.files.values())
        if "mini.json" in self.files or self.read("tokyo.wpk", 4) == b"WPZ1":
            raise Refused("This is the smaller data of the Mini or Micro edition. The other editions need the full data: choose another build, or convert the game.")
        if self.read("menu.bin", 4) != b"WMN3":  # (what src/anm.c reads; a console port's data is packed in another way)
            raise Refused("This data is packed for another device, or it is too old for this version. Choose a build for a PC, Switch or Android, or convert the game.")
        self.region = region_of(self.read("phys.img"))
        if not self.region:
            raise Refused("This data was not made from a version of the game this setup knows, or its physics were changed. Convert the game instead.")
        self.gemballa = any(n.startswith("cars/gem_") for n in self.files)

    def read(self, name, n=-1):
        with self.open(name) as f:
            return f.read(n)

    def open(self, name):
        return self.zip.open(self.top + name) if self.zip else open(os.path.join(self.folder, *name.split("/")), "rb")

    def beside(self, name):
        """the earlier build's save, mods or dlc folder: next to its data"""
        d = os.path.join(os.path.dirname(self.folder), name) if self.folder else ""
        return d if os.path.isdir(d) and os.listdir(d) else None

    def comes(self, out):
        """what comes along into the folder `out`: only where there is nothing yet"""
        return [n for n in ("save", "mods", "dlc") if self.beside(n) and not (os.path.isdir(os.path.join(out, n)) and os.listdir(os.path.join(out, n)))]

    def about(self, out):
        return {"region": self.region, "gemballa": self.gemballa, "size": self.size, "built": (self.info or {}).get("built"),
                "comes": self.comes(out)}


def stamp(src):
    """the build-info.json of the taken data. Without one of its own nothing is said about the tools that made it, so that the setup knows it
    cannot tell what is out of date. `adopted`: the generated sources here belong to other data until the next data step"""
    i = dict(src.info or {})
    if i.get("main_md5") != MAIN[src.region]:  # (another build's file beside this data)
        i = {}
    i.update(main_md5=MAIN[src.region], region=src.region, adopted=True)
    if not src.gemballa:
        i["gemballa"] = None
    elif not isinstance(i.get("gemballa"), dict):
        i["gemballa"] = {"dir": None, "main_md5": MAIN["Japan"]}
    return i


def recover(data):
    """puts the data back that a take-over had moved aside when the computer went off in that moment"""
    if os.path.isdir(data + ".old") and not os.path.isdir(data):
        os.rename(data + ".old", data)


def adopt(path, data):
    """`path`'s data copied to the folder `data` (the old one there is replaced only when the copy is whole). Returns what came along."""
    src = Source(path)
    if src.folder and os.path.realpath(src.folder) == os.path.realpath(data):
        raise Refused("That is the data this setup already uses.")
    out = os.path.dirname(data)
    os.makedirs(out, exist_ok=True)
    about = src.about(out)
    need = src.size + SPARE + sum(os.path.getsize(os.path.join(dp, f)) for n in about["comes"] for dp, _, fn in os.walk(src.beside(n)) for f in fn)
    free = shutil.disk_usage(out).free
    if free < need:
        raise Refused("There is not enough free space here: %.1f GB are needed, %.1f GB are free." % (need / 1e9, free / 1e9))
    new, old = data + ".new", data + ".old"
    shutil.rmtree(new, ignore_errors=True)
    done, t0, shown = 0, time.time(), 0.0
    try:
        for name in sorted(src.files):
            if name == "build-info.json":
                continue
            to = os.path.join(new, *name.split("/"))
            os.makedirs(os.path.dirname(to), exist_ok=True)
            with src.open(name) as r, open(to, "wb") as w:
                shutil.copyfileobj(r, w, 1 << 20)
            if os.path.getsize(to) != src.files[name]:
                raise OSError("%s was not copied whole" % name)
            done += src.files[name]
            if time.time() - shown > 0.5:
                shown = time.time()
                gui_bar(done / src.size, "%.1f of %.1f GB" % (done / 1e9, src.size / 1e9), int((shown - t0) * (src.size - done) / max(1, done)))
        with open(os.path.join(new, "build-info.json"), "w", encoding="utf-8") as f:
            json.dump(stamp(src), f, indent=1)
        if os.path.isdir(old):
            shutil.rmtree(old)
        if os.path.isdir(data):
            os.rename(data, old)
        os.rename(new, data)
    except BaseException:
        shutil.rmtree(new, ignore_errors=True)
        if os.path.isdir(old) and not os.path.isdir(data):
            os.rename(old, data)
        raise
    shutil.rmtree(old, ignore_errors=True)
    for name in about["comes"]:
        shutil.copytree(src.beside(name), os.path.join(out, name), dirs_exist_ok=True)
    say("Copied %d files (%.1f GB) into %s." % (len(src.files), src.size / 1e9, data))
    return about
