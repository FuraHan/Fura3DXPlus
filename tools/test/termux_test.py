"""The phone's setup (setup-termux.sh, tools/setup_termux.py) on a Linux PC: a pretend Termux, phone storage and game, and a local repository with
release tags. The conversion and the app's build are stand-ins that write small files: what is tested is what the script chooses, updates, frees and
removes. Run: python3 tools/test/termux_test.py   (needs git and the setup's Python packages)"""
import hashlib
import json
import os
import pty
import re
import select
import shutil
import signal
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
KNOWN = {"Export": "aac96862372ee774a14096792fc40c13", "Japan": "22b9bbcc5a0cefd42a4e83b2dd892c98"}
T = tempfile.mkdtemp(prefix="fura-termux-")
HOME, SD, REPO, PREFIX = (os.path.join(T, d) for d in ("home", "sdcard", "repo", "com.termux/files/usr"))
COPY = os.path.join(HOME, "Fura3DXPlus")


def write(path, text, mode=0o644):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w") as f:
        f.write(text)
    os.chmod(path, mode)


def git(*a):
    subprocess.run(["git", "-C", REPO, "-c", "user.name=t", "-c", "user.email=t@t", "-c", "commit.gpgsign=false", "-c", "tag.gpgsign=false"] + list(a), check=True, capture_output=True)


def release(version, tag=None):
    p = os.path.join(REPO, "tools", "setup_gui", "Cargo.toml")
    s = re.sub(r'(?m)^version = ".*"', 'version = "%s"' % version, open(p).read(), count=1)
    write(p, s)
    write(os.path.join(REPO, "which.txt"), tag or "main after " + version)
    git("add", "-Af")
    git("commit", "-qm", version)
    if tag:
        git("tag", tag)


def prepare():
    for v in KNOWN:
        d = os.path.join(SD, "Games", v)
        write(os.path.join(d, "main"), "the pretend %s main" % v)
        write(os.path.join(d, "data", "sprite" if v == "Japan" else "sprite-us", "a"), "x")
    for c in ("gem_964_38RS", "gem_964_RSR", "gem_997_AVA"):
        write(os.path.join(SD, "Games", "Japan", "data", "car", c, "car.lua"), "x")
    files = subprocess.run(["git", "ls-files", "-co", "--exclude-standard", "--", "*.py", "*.sh", "tools", "src/*.c"], cwd=ROOT, capture_output=True, text=True, check=True).stdout.split("\n")
    fake = {KNOWN[v]: hashlib.md5(("the pretend %s main" % v).encode()).hexdigest() for v in KNOWN}
    for f in filter(None, files):
        to = os.path.join(REPO, f)
        os.makedirs(os.path.dirname(to), exist_ok=True)
        shutil.copy2(os.path.join(ROOT, f), to)
        if f.endswith(".py"):
            s = open(to, encoding="utf-8").read()
            for a, b in fake.items():
                s = s.replace(a, b)
            write(to, s, 0o755)
    note = "import os, sys\nopen(os.environ['RAN'], 'a').write(os.path.basename(sys.argv[0]) + ' ' + ' '.join(sys.argv[1:]) + ' | gem ' + os.environ.get('SUPER3DX_GEMBALLA', '-') + '\\n')\n"
    write(os.path.join(REPO, "tools", "pipeline.py"), note + "from os.path import *\nR = dirname(dirname(abspath(__file__)))\n"
          "def drop_gemballa(d): return []\ndef main():\n    d = join(R, 'output', 'data'); os.makedirs(d, exist_ok=True)\n"
          "    [open(join(d, f), 'w').write('data' * 100) for f in ('menu.bin', 'phys.img')]\n"
          "if __name__ == '__main__': main()\n")
    write(os.path.join(REPO, "tools", "mini.py"), note + "o = sys.argv[sys.argv.index('--out') + 1]\nos.makedirs(o, exist_ok=True)\nopen(o + '/menu.bin', 'w').write('mini')\n")
    write(os.path.join(REPO, "platform", "android", "build_apk.py"), note + "a = sys.argv\nopen(a[a.index('--out') + 1], 'w').write('apk')\nopen(a[a.index('--keystore') + 1], 'a').write('')\n")
    b = open(os.path.join(REPO, "build.py"), encoding="utf-8").read()  # (build.py data: only the conversion's stand-in)
    write(os.path.join(REPO, "build.py"), b.replace("import argparse", "import sys\nif sys.argv[1:2] == ['data']:\n    import runpy; sys.argv = ['tools/pipeline.py'] + sys.argv[1:]\n"
                                                      "    sys.exit(runpy.run_path(__file__.replace('build.py', 'tools/pipeline.py'), run_name='__main__') and 0)\nimport argparse", 1))
    subprocess.run(["git", "init", "-qb", "main", REPO], check=True)
    release("1.7.9", "v1.7.9")
    release("1.7.10", "v1.7.10")
    git("tag", "v1.9.0-test")  # (not a release)
    release("1.7.10")
    for c in ("pkg", "apt", "dpkg", "termux-wake-lock", "termux-setup-storage"):
        write(os.path.join(PREFIX, "bin", c), "#!/bin/sh\nexit 0\n", 0o755)
    write(os.path.join(PREFIX, "bin", "python"), "#!/bin/sh\nexec '%s' \"$@\"\n" % sys.executable, 0o755)
    for d in (HOME, os.path.join(HOME, "storage", "shared"), os.path.join(SD, "Download")):
        os.makedirs(d, exist_ok=True)


def run(answers="", *args, repo=REPO):
    """the script as a player pastes it (from a pipe), the answers typed at the keyboard; (its output, what the stand-ins were asked to do)"""
    ran = os.path.join(T, "ran.txt")
    write(ran, "")
    env = dict(HOME=HOME, PREFIX=PREFIX, PATH=os.path.join(PREFIX, "bin") + ":/usr/bin:/bin", FURA_REPO=repo, FURA_SHARED=SD, RAN=ran, TERM="dumb", LANG="C.UTF-8", PYTHONDONTWRITEBYTECODE="1")
    pid, fd = pty.fork()
    if not pid:
        os.chdir(HOME)
        os.execvpe("bash", ["bash", "-c", 'cat "$0" | bash -s -- "$@"', os.path.join(ROOT, "setup-termux.sh")] + list(args), env)
    os.write(fd, "".join(a + "\n" for a in answers.split()).encode())
    out = b""
    while True:
        if not select.select([fd], [], [], 20)[0]:
            os.kill(pid, signal.SIGKILL)
            raise AssertionError("it waits for an answer:\n" + out.decode("utf-8", "replace")[-2500:])
        try:
            b = os.read(fd, 65536)
        except OSError:
            break
        if not b:
            break
        out += b
    os.waitpid(pid, 0)
    return out.decode("utf-8", "replace").replace("\r", ""), open(ran).read()


def has(text, *words):
    for w in words:
        assert w in text, "not there: %r in\n%s" % (w, text[-3000:])


def lacks(text, *words):
    for w in words:
        assert w not in text, "should not be there: %r in\n%s" % (w, text[-3000:])


def at():
    return open(os.path.join(COPY, "which.txt")).read()


def main():
    prepare()
    out, ran = run(repo=os.path.join(T, "nowhere"))
    has(out, "Could not reach")
    assert not os.path.exists(COPY)

    out, ran = run("1 1")  # Full, English with the Gemballa cars
    has(out, "Downloading Fura3DXPlus v1.7.10", "Both versions of the game are here", "The app is ready")
    assert at() == "v1.7.10"
    has(ran, "pipeline.py data " + os.path.join(SD, "Games", "Export"), "| gem " + os.path.join(SD, "Games", "Japan"), "--pkg com.furahan.fura3dxplus --label Fura3DXPlus --embed " + os.path.join(COPY, "output/data"))
    lacks(ran, "--lite", "mini.py")
    assert os.path.isfile(os.path.join(SD, "Download", "Fura3DXPlus.apk")) and os.path.isfile(os.path.join(SD, "Fura3DXPlus", "signing-key.keystore"))

    out, ran = run("1")  # the same again: nothing to convert, no questions about the edition or the game
    has(out, "is here, the newest release", "Welcome back", "nothing to convert")
    lacks(out, "Which edition", "Both versions")
    lacks(ran, "pipeline.py")

    out, ran = run("2 4 3")  # Micro, Japanese
    has(ran, "pipeline.py data " + os.path.join(SD, "Games", "Japan"), "| gem -", "mini.py", "--pkg com.furahan.fura3dxplus.micro", "--embed " + os.path.join(COPY, "output/mini/data"), "--lite")
    out, ran = run("n", "--edition", "mini", os.path.join(SD, "Games", "Japan"))
    has(ran, "--pkg com.furahan.fura3dxplus.mini")
    lacks(ran, "--lite")

    release("1.8.0", "v1.8.0")
    out, ran = run("1", repo=os.path.join(T, "nowhere"))  # no connection: the copy there is used
    has(out, "carrying on with v1.7.10", "The app is ready")
    out, ran = run("5")
    has(out, "Updating Fura3DXPlus: v1.7.10 to v1.8.0")
    assert at() == "v1.8.0"
    release("1.8.1")
    run("5", "--main")
    assert at() == "v1.8.0" or at() == "main after 1.8.1"
    assert at() == "main after 1.8.1"
    out, ran = run("5")  # never back to an older release
    assert at() == "main after 1.8.1", at()

    os.rename(os.path.join(SD, "Games", "Japan"), os.path.join(T, "Japan"))
    out, ran = run("1")  # the last game is gone: looks again, one version only
    has(out, "not where it was", "Found the Export version", "Gemballa cars could be added")

    out, ran = run("3 1 9 4")  # (9: no such line, asked again)
    has(out, "What can go?", "Gone:")
    assert not os.path.exists(os.path.join(COPY, "output", "data"))

    out, ran = run("4 no")
    has(out, "Nothing was removed")
    os.remove(os.path.join(COPY, ".super3dx", "termux-copy"))
    env = dict(os.environ, HOME=HOME)
    r = subprocess.run([sys.executable, "-c", "import sys; sys.path.insert(0, 'tools'); import setup_termux as s; sys.exit(s.remove_all())"], cwd=COPY, env=env, input="yes\n", capture_output=True, text=True)
    assert r.returncode == 1 and "left alone" in r.stdout and os.path.isdir(COPY), r
    outside = os.path.join(T, "outside")
    write(os.path.join(outside, "keep.txt"), "x")
    os.symlink(outside, os.path.join(COPY, "link"))
    out, ran = run("4 yes")
    has(out, "Removed.")
    assert not os.path.exists(COPY) and os.path.isfile(os.path.join(outside, "keep.txt"))
    assert os.path.isfile(os.path.join(SD, "Fura3DXPlus", "signing-key.keystore")) and os.path.isfile(os.path.join(SD, "Games", "Export", "main"))

    write(os.path.join(COPY, "mine.txt"), "x")  # somebody's own folder of that name
    out, ran = run("1 1")
    has(out, "is not a copy this script made")
    assert os.listdir(COPY) == ["mine.txt"]
    print("the phone's setup: all good")


if __name__ == "__main__":
    try:
        main()
    finally:
        shutil.rmtree(T, ignore_errors=True)
