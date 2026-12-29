"""The setup's update check: is there a newer Fura3DXPlus on GitHub, and if so, bring this folder up to date (the Setup app, setup.py's menu, build.py update).

A folder from the releases page follows the releases: the source code archive of the newest one is downloaded (the Setup app is in it), and the files that differ are
replaced (the old ones are kept in build/update-backup/<time>/, so a change of your own is not lost). Only the setup's own files are touched: never output/, build/, the tools
downloaded into .super3dx/, a built game or a save. A git checkout is updated with git (fetch, then a fast-forward pull of main). What the build does after (the quick player
rebuild, or converting the data again) is the setup's own decision, from what changed.

Testing: FURA_RELEASES=<URL of another "latest release" JSON>; SUPER3DX_NO_UPDATE=1 skips the check. Test: tools/test/updater_test.py
"""
import os
import re
import shutil
import signal
import subprocess
import tempfile
import time
import zipfile
import zlib

REPO = "FuraHan/Fura3DXPlus"
BRANCH = "main"
LATEST = "https://api.github.com/repos/%s/releases/latest" % REPO  # (never a draft or a test release)
KEEP = ("output/", "data/", "build/", ".super3dx/", ".git/", "experimental/")  # never replaced or removed by an update (an archive has none of them, but a rule is safer than a hope)
VERSION_FILE = "tools/setup_gui/Cargo.toml"  # (written last: an update cut off part way is offered again)
LIST = "package-files.txt"  # (what the last update brought, one path a line: what a newer version lacks can go)
WIN_APP = "setup-gui.exe"


def _git(root, *args):
    r = subprocess.run(["git", *args], cwd=root, capture_output=True, text=True)
    return r.returncode, r.stdout.strip()


def is_git(root, which):
    return bool(which("git")) and os.path.exists(os.path.join(root, ".git"))


def _version_in(text):
    m = re.search(r'(?m)^version = "(\d+(?:\.\d+)*)"', text)
    return m.group(1) if m else ""


def here(root):
    try:
        with open(os.path.join(root, VERSION_FILE), encoding="utf-8") as f:
            return _version_in(f.read())
    except OSError:
        return ""


def _order(v):
    return [int(n) for n in v.split(".")]


def newest(root, get_json):
    """the newest release, when it is newer than this folder: {version, page, url, old}, old: the archive of this folder's version; else None. Never raises"""
    if os.environ.get("SUPER3DX_NO_UPDATE"):
        return None
    try:
        d = get_json(os.environ.get("FURA_RELEASES") or LATEST)
        tag, mine = d["tag_name"], here(root)
        if not re.fullmatch(r"v\d+(\.\d+)*", tag) or not mine or _order(tag[1:]) <= _order(mine):
            return None
        url = d["zipball_url"]
        return {"version": tag[1:], "page": "https://github.com/%s/releases/tag/%s" % (REPO, tag), "url": url, "old": url.replace(tag, "v" + mine)}
    except Exception:  # (no connection, a limit, an answer that is not what it should be: the setup goes on without)
        return None


def _safe_rel(name):
    """the path inside the archive (its top folder cut off), or None for anything that must not be written"""
    parts = name.replace("\\", "/").split("/")[1:]
    if not parts or not parts[-1] or any(p in ("", ".", "..") or ":" in p for p in parts):
        return None
    rel = "/".join(parts)
    return None if rel.startswith(KEEP) else rel


def _unpack(path):
    """{path inside: (bytes, whether it is a program)} of an archive's files"""
    with zipfile.ZipFile(path) as z:
        return {_safe_rel(i.filename): (z.read(i), bool((i.external_attr >> 16) & 0o100)) for i in z.infolist() if not i.is_dir() and _safe_rel(i.filename)}


def _same(a, b):
    return a == b or b"\0" not in a[:4096] and a.replace(b"\r\n", b"\n") == b.replace(b"\r\n", b"\n")


def _read(p):
    try:
        with open(p, "rb") as f:
            return f.read()
    except OSError:
        return None


def _swap_in(root, new, had):
    """the archive's files into this folder; those of `had` (paths) that it lacks go. What is replaced or goes is saved first. Returns (how many changed, the backup folder or None)"""
    bak = os.path.join(root, "build", "update-backup", time.strftime("%Y%m%d-%H%M%S"))
    path = lambda rel, base=root: os.path.join(base, *rel.split("/"))  # noqa: E731
    todo = [r for r in new if (lambda old: old is None or not _same(old, new[r][0]))(_read(path(r)))]
    gone = [r for r in had if r and r not in new and _safe_rel("x/" + r) and os.path.isfile(path(r))]
    for rel in todo + gone:
        if os.path.isfile(path(rel)):
            os.makedirs(os.path.dirname(path(rel, bak)), exist_ok=True)
            shutil.copy2(path(rel), path(rel, bak))
    for rel in sorted(todo, key=lambda r: r == VERSION_FILE):
        p, (data, program) = path(rel), new[rel]
        os.makedirs(os.path.dirname(p), exist_ok=True)
        with open(p + ".new", "wb") as f:
            f.write(data)
        if program or os.path.isfile(p) and os.access(p, os.X_OK):
            os.chmod(p + ".new", 0o755)
        if rel == WIN_APP and os.name == "nt" and os.path.isfile(p):  # (Windows does not let go of a program that runs, but it can be renamed)
            old = p + ".old"
            if os.path.isfile(old):
                os.remove(old)
            os.replace(p, old)
        os.replace(p + ".new", p)
    for rel in gone:
        os.remove(path(rel))
    return len(todo) + len(gone), bak if os.path.isdir(bak) else None


def install(root, rel, say, download):
    """the release `rel` (newest()) into this folder; True when it is done. A failure before the files are swapped changes nothing"""
    os.makedirs(os.path.join(root, ".super3dx"), exist_ok=True)
    tmp = tempfile.mkdtemp(prefix="update-", dir=os.path.join(root, ".super3dx"))
    try:
        z = os.path.join(tmp, "new.zip")
        if not download(rel["url"], z):
            say("\nThe update could not be downloaded. Check the connection and try again. Nothing was changed.")
            return False
        try:
            new = _unpack(z)
        except (OSError, EOFError, zipfile.BadZipFile, zlib.error) as e:
            say("\nThe download could not be unpacked (%s). Nothing was changed." % e)
            return False
        if not {"setup.py", "build.py", VERSION_FILE} <= set(new) or _version_in(new[VERSION_FILE][0].decode("utf-8", "replace")) != rel["version"]:
            say("\nThe download is not Fura3DXPlus v%s. Nothing was changed." % rel["version"])
            return False
        had = (_read(os.path.join(root, LIST)) or b"").decode("utf-8", "replace").split("\n")
        if had == [""]:  # (the first update of this folder: its own version's archive says what was in it. Without it nothing is taken away)
            try:
                had = list(_unpack(z)) if download(rel["old"], z) else []
            except (OSError, EOFError, zipfile.BadZipFile, zlib.error):
                had = []
        new[LIST] = ("\n".join(sorted(new)).encode(), False)
        old = signal.signal(signal.SIGINT, signal.SIG_IGN)  # (a second's work that is not left half done)
        try:
            n, bak = _swap_in(root, new, had)
        finally:
            signal.signal(signal.SIGINT, old)
        say("\nUpdated to v%s: %d files%s. Your game, data and saves were not touched." % (rel["version"], n, ", the old ones are in " + os.path.relpath(bak, root) if bak else ""))
        return True
    except OSError as e:
        say("\nThe update stopped: %s\nRun it again to finish it (the files it replaced are in build/update-backup)." % e)
        return False
    finally:
        shutil.rmtree(tmp, ignore_errors=True)


def check(root, say, yes, which, get_json, download):
    """Look for a newer version and offer to install it. Returns "none" (nothing happened), "updated" (sources replaced: the caller restarts itself) or
    "failed". Never raises for a network problem."""
    if os.environ.get("SUPER3DX_NO_UPDATE"):
        return "none"
    if not is_git(root, which):
        rel = newest(root, get_json)
        if not rel:
            say("\nNo newer release found (this is v%s)." % here(root))
            return "none"
        say("\nFura3DXPlus v%s is out (this is v%s). What is new: %s" % (rel["version"], here(root), rel["page"]))
        if not yes("Update now? Your game, data and saves stay as they are."):
            return "none"
        return "updated" if install(root, rel, say, download) else "failed"
    _git(root, "fetch", "--quiet", "origin", BRANCH)
    rc, n = _git(root, "rev-list", "--count", "HEAD..origin/" + BRANCH)
    if rc != 0 or n in ("", "0"):
        say("\nNothing newer found on GitHub.")
        return "none"
    say("\nA newer Fura3DXPlus is available: %s commit(s) ahead." % n)
    if not yes("Download the update from GitHub now? (git pull)"):
        return "none"
    r = subprocess.run(["git", "pull", "--ff-only"], cwd=root)
    if r.returncode:
        say("\nCould not update automatically (you probably have changes of your own in this folder). Carrying on with what is here.")
        return "failed"
    return "updated"
