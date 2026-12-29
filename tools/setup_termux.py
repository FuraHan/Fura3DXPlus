"""The phone's own setup (setup-termux.sh runs it, in Termux): the game folder found and checked, the data converted (or brought up to date),
the app built from the ready-made parts with the data inside, signed with a key kept beside it in the phone's storage, and handed to Android's
installer. Four steps, few questions: the script does the thinking (docs/ANDROID_ON_DEVICE.md). Started again, it offers an update with the same
choices, others, more free space, or removing it all."""
import argparse
import json
import os
import shutil
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from setupkit import ROOT, say, ask, yes, step, run_logged, explain_failure, scan_games, DATA_WEIGHTS  # noqa: E402

sys.path.insert(0, ROOT)
import build  # noqa: E402  (build.py: the game picker, the data's fingerprints)

SHARED = os.environ.get("FURA_SHARED", "/sdcard")  # (another folder: tools/test/termux_test.py)
OUT_DIR = os.path.join(SHARED, "Download")
KEEP = os.path.join(SHARED, "Fura3DXPlus")  # (the signing key and the apps: in the phone's storage, kept if Termux is removed)
DATA = build.DATA_DIR  # (output/data, what tools/pipeline.py writes)
MINI_DATA = os.path.join(ROOT, "output", "mini", "data")
CHOICES = os.path.join(ROOT, ".super3dx", "termux.json")
# each edition's app, its name and what it is (the ids and names: build.py android_build)
EDITIONS = {"full": ("com.furahan.fura3dxplus", "Fura3DXPlus", "every feature of this fork"),
            "lite": ("com.furahan.fura3dxplus.lite", "Fura3DXPlus Lite", "Super3DX+ as it is, with only the fixes for each platform"),
            "mini": ("com.furahan.fura3dxplus.mini", "Fura3DXPlus Mini", "experimental: Full with smaller data (about 0.5 GB)"),
            "micro": ("com.furahan.fura3dxplus.micro", "Fura3DXPlus Micro", "experimental: Lite with smaller data (about 0.5 GB)")}


def pick(question, lines, default=1):
    """the number of the chosen line, 1 on"""
    say("\n" + question)
    for i, l in enumerate(lines, 1):
        say("  %d) %s" % (i, l))
    while True:
        a = ask("Which one? [%d] " % default, str(default)).strip()
        if a.isdigit() and 1 <= int(a) <= len(lines):
            return int(a)


def pick_edition(now="full"):
    names = list(EDITIONS)
    return names[pick("Which edition?", ["%s: %s" % (n.capitalize(), EDITIONS[n][2]) for n in names], names.index(now) + 1) - 1]


def pick_game(found):
    """(game folder, the Japan copy its Gemballa cars come from or "none") among the copies found, or (folder or None, None): build.choose_game asks"""
    by = {}
    for g, v in found:
        by.setdefault(v, []).append(g)
    ex, jp = by.get("Export"), by.get("Japan")
    if not ex and not jp or any(len(l) > 1 for v, l in by.items() if v):  # (none, or several copies of one version)
        return pick_found(found), None
    if ex and jp:
        say("\nBoth versions of the game are here:\n  Export: %s\n  Japan:  %s" % (ex[0], jp[0]))
        n = pick("What should the app be?", ["English, with the three Gemballa cars from the Japan version", "English, without them", "Japanese (it has them)"])
        return [(ex[0], jp[0]), (ex[0], "none"), (jp[0], "none")][n - 1]
    say("\nFound the %s version of the game:\n  %s" % (("Export", ex[0]) if ex else ("Japan", jp[0])))
    say("With the Japan version on this device too, the three Gemballa cars could be added." if ex else
        "With the Export version on this device too, the app could be in English, with the Gemballa cars from this one.")
    return (ex or jp)[0], "none"


def size_of(path):
    if os.path.isfile(path):
        return os.path.getsize(path)
    return sum(os.lstat(os.path.join(dp, f)).st_size for dp, _, fn in os.walk(path) for f in fn)


def free_space():
    """the parts that can be made again, each with its size and what it costs to do without"""
    apks = [os.path.join(OUT_DIR, e[1].replace(" ", "") + ".apk") for e in EDITIONS.values()]
    parts = [("The converted data", [DATA], "the next update converts the whole game again"),
             ("The smaller data of Mini and Micro", [os.path.dirname(MINI_DATA)], "they make it again from the data above"),
             ("The compiled parts", [os.path.join(ROOT, "build")], "the next update compiles the whole game again"),
             ("The app files in Download", apks, "the installed app does not need them")]
    while True:
        there = [(n, [p for p in ps if os.path.exists(p)], why) for n, ps, why in parts]
        there = [(n, ps, why, sum(map(size_of, ps))) for n, ps, why in there if ps]
        if not there:
            say("\nThere is nothing left to clean up.")
            return 0
        n = pick("What can go? (%.1f GB are free now)" % (shutil.disk_usage(ROOT).free / 1e9),
                 ["%s, %.1f GB: %s" % (n, s / 1e9, why) for n, _, why, s in there] + ["nothing (more)"], len(there) + 1)
        if n > len(there):
            return 0
        for p in there[n - 1][1]:
            shutil.rmtree(p) if os.path.isdir(p) and not os.path.islink(p) else os.remove(p)
        say("Gone: %.1f GB." % (there[n - 1][3] / 1e9))


def remove_all():
    """this folder, when it is the one the script made; the app, its saves and the signing key stay"""
    own = os.path.join(os.path.expanduser("~"), "Fura3DXPlus")
    if os.path.realpath(ROOT) != os.path.realpath(own) or os.path.islink(own) or not os.path.isfile(os.path.join(ROOT, ".super3dx", "termux-copy")):
        say("\nThis copy of the code was not made by the script, so it is left alone. Delete it yourself if you do not need it:\n    " + ROOT)
        return 1
    say("\nThis removes the code, the converted data and everything built here (%.1f GB):\n    %s" % (size_of(ROOT) / 1e9, ROOT))
    say("The installed app and its saves stay, and so does the signing key in %s (an update needs it)." % KEEP)
    if ask("Type yes to remove it: ").strip().lower() != "yes":
        say("Nothing was removed.")
        return 0
    os.chdir(os.path.dirname(own))
    shutil.rmtree(own)
    say("Removed.")
    return 0


def last_choices():
    """what the last finished run built (edition, game, japan), or None"""
    try:
        with open(CHOICES, encoding="utf-8") as f:
            c = json.load(f)
        return c if c["edition"] in EDITIONS and c["game"] and c["japan"] else None
    except (OSError, ValueError, KeyError, TypeError):
        return None


def make_mini(log):
    """output/mini/data from output/data, with the setup's usual cuts (setup.py --edition mini)"""
    say("\nMaking the smaller data (a few minutes)...")
    return run_logged([sys.executable, os.path.join(ROOT, "tools", "mini.py"), "--src", DATA, "--out", MINI_DATA], log + ".mini.txt")


def pick_found(found):
    """the game folder to start from among those found: asked only when there is a choice"""
    usable = [(g, v) for g, v in found if v]
    if len(usable) == 1:
        return usable[0][0]
    if not usable:
        return None
    say("\nI found these copies of the game:")
    for i, (g, v) in enumerate(usable, 1):
        say("  %d) %s  (%s version)" % (i, g, v))
    say("  %d) another folder" % (len(usable) + 1))
    while True:
        a = ask("Which one? [1] ", "1").strip()
        if a.isdigit() and 1 <= int(a) <= len(usable):
            return usable[int(a) - 1][0]
        if a.isdigit() and int(a) == len(usable) + 1:
            return None


def keystore():
    """the signing key: the one kept in the phone's storage (so a reinstalled Termux signs the same way), else the one here, else a new one"""
    here = os.path.join(ROOT, ".super3dx", "android", "debug.keystore")
    kept = os.path.join(KEEP, "signing-key.keystore")
    os.makedirs(os.path.dirname(here), exist_ok=True)
    if os.path.isfile(kept) and not os.path.isfile(here):
        shutil.copyfile(kept, here)
    return here, kept


def data_plan(md5, jp):
    """what the data needs: ("none" | "steps" | "all", [the quick steps])"""
    info = build.read_info(DATA)
    import setup  # (setup.py: the same rules as on a PC)
    kind, redo = setup.data_work(os.path.isfile(os.path.join(DATA, "menu.bin")), info, md5, jp)
    return {"none": "none", "quick": "steps"}.get(kind, "all"), redo or []


def run(argv):
    ap = argparse.ArgumentParser(description="Fura3DXPlus built on the phone itself")
    ap.add_argument("folder", nargs="?", help="the game's folder, if it is not found by itself")
    ap.add_argument("--edition", choices=list(EDITIONS))
    ap.add_argument("--lite", action="store_const", const="lite", dest="edition", help="short for --edition lite")
    a = ap.parse_args(argv)
    last = last_choices()
    again = None  # (the last run's choices, when they count again)
    if last and not argv:
        n = pick("Welcome back. Your last app here: %s." % EDITIONS[last["edition"]][1],
                 ["Update it: the same edition and game", "Another edition or another game", "Free some space", "Remove everything", "Nothing, thanks"])
        if n > 2:
            return [free_space, remove_all, lambda: 0][n - 3]()
        again = last if n == 1 else None

    total = 4
    step(1, total, "the tools")
    build.ensure_modules()
    say("Python, the compiler and ffmpeg: ready.")
    for stream in (sys.stdout, sys.stderr):
        try:
            stream.reconfigure(errors="replace")
        except Exception:
            pass
    free = shutil.disk_usage(ROOT).free / 2 ** 30
    if free < 8:
        say("\nOnly %.0f GB free here: the data and the app need about 8 GB while they are made (and the installed app 3 GB)." % free)
        if not yes("Carry on anyway?", False):
            return 1

    step(2, total, "your game")
    edition = a.edition or (again["edition"] if again else pick_edition(last["edition"] if last else "full"))
    folder, japan, also = a.folder, None, []
    if again and build.find_game(again["game"]) and (again["japan"] == "none" or build.find_game(again["japan"])):
        folder, japan = again["game"], again["japan"]
    elif not folder:
        if again:
            say("The game is not where it was the last time.")
        say("Looking for your game in the phone's storage...")
        found = scan_games([SHARED])
        also = [g for g, _ in found]
        folder, japan = pick_game(found)
    small = edition in ("mini", "micro")
    lite = edition in ("lite", "micro")
    picked = build.choose_game(folder, japan, also)
    if not picked:
        return 1
    game, md5, region, jp = picked
    if jp:
        os.environ["SUPER3DX_GEMBALLA"] = jp
    else:
        os.environ.pop("SUPER3DX_GEMBALLA", None)
    pkg, label, _ = EDITIONS[edition]

    step(3, total, "the game's data")
    how, steps = data_plan(md5, jp)
    log = os.path.join(ROOT, "build", "logs", "termux-%s.txt" % time.strftime("%Y%m%d-%H%M%S"))
    t0 = time.time()
    if how == "none":
        say("The data from your last build is still up to date: nothing to convert.")
    else:
        if how == "all":
            say("Converting the game's data: about 10 minutes on a handheld, nothing to do meanwhile. Keep the device plugged in and Termux open.")
            cmd = [sys.executable, os.path.join(ROOT, "build.py"), "data", game]
            weights = DATA_WEIGHTS
        else:
            say("Most of the data from your last build is still good: only %s made again (a few minutes)." % ", ".join(steps))
            cmd = [sys.executable, os.path.join(ROOT, "tools", "pipeline.py"), "gen", game, "--phys"]
            weights = None
        say("(everything is also written to %s)\n" % os.path.relpath(log, ROOT))
        rc = run_logged(cmd, log, weights, "converting")
        for s in (steps if how == "steps" and rc == 0 else []):
            if s not in build.GEN_STEPS:
                rc = run_logged([sys.executable, os.path.join(ROOT, "tools", "pipeline.py"), "convert", game, "--only", s], log + "." + s + ".txt")
                if rc:
                    break
        if rc:
            explain_failure(log, rc)
            return 1
        if region == "Export" and not jp:
            build.drop_gemballa(DATA)
        build.write_info(DATA, md5, region, game)
    if small and make_mini(log):
        say("\nThe smaller data could not be made (the message is above).")
        return 1
    say("Data ready (%d minutes)." % ((time.time() - t0) // 60))

    step(4, total, "the app")
    ks, kept = keystore()
    out = os.path.join(OUT_DIR, "%s.apk" % label.replace(" ", ""))
    rc = subprocess.run([sys.executable, os.path.join(ROOT, "platform", "android", "build_apk.py"), "--out", out, "--pkg", pkg, "--label", label,
                         "--embed", MINI_DATA if small else DATA, "--keystore", ks] + (["--lite"] if lite else []), cwd=ROOT).returncode
    if rc:
        say("\nThe app could not be built (the message is above). Run this again after fixing it; the data is kept.")
        return 1
    with open(CHOICES, "w", encoding="utf-8") as f:
        json.dump({"edition": edition, "game": game, "japan": jp or "none"}, f)
    os.makedirs(KEEP, exist_ok=True)
    if not os.path.isfile(kept):
        shutil.copyfile(ks, kept)
        say("\nThe app's signing key is kept in %s: an update installs over the app (keeping your saves) only when it is signed with it, so "
            "keep that file." % kept)
    say("\nThe app is ready: %s" % out)
    say("To install it: Android asks which app opens it; choose Package installer (not Termux), allow installing from this source if asked,")
    say("then Install. It keeps your saves when it updates an earlier one built here. The first start copies the data: a minute or two.")
    if shutil.which("termux-open") and yes("\nOpen the installer now?"):
        subprocess.run(["termux-open", "--content-type", "application/vnd.android.package-archive", out])
    say("\nAfter a new version of Fura3DXPlus, run the same command again: it updates the code and redoes only what changed.")
    say("The converted data (about 3 GB) is kept for that. The same command can also free that space, or remove everything.")
    return 0


if __name__ == "__main__":
    try:
        sys.exit(run(sys.argv[1:]))
    except KeyboardInterrupt:
        sys.exit("\nStopped. Run the same command again whenever you like: finished work is kept.")
