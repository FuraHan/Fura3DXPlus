#!/usr/bin/env python3
"""sample.py LOG ELF [FROM_BLOCK]: sample.c's samples as ms a frame, a line a function (the blocks of 5 s from FROM_BLOCK on, 5: in the race)"""
import collections, os, re, subprocess, sys
log, elf, first = sys.argv[1], sys.argv[2], int(sys.argv[3]) if len(sys.argv) > 3 else 5
NM = os.path.expanduser("~/pspdev/bin/psp-nm")
sym = {n: int(a, 16) for a, _, n in (l.split() for l in subprocess.check_output([NM, elf], text=True).splitlines() if len(l.split()) == 3)}
at = {a: n for n, a in sym.items()}
frames = every = 0; H = collections.Counter(); base = 0; k = 0
for l in open(log, errors="replace"):
    m = re.search(r"sample base (\w+) frames (\d+) all (\d+) audio (\d+) wait (\d+)", l)
    if m:
        k += 1; base = int(m[1], 16) - sym["sample_out"]
        if k >= first: frames += int(m[2]); every += int(m[3]); H["(audio thread)"] += int(m[4]); H["(waiting)"] += int(m[5])
    elif l.startswith("samples") and k >= first:
        for a, n in re.findall(r"(\w+):(\d+)", l): H[at.get(int(a, 16) - base, a)] += int(n)
print("%d frames, %.1f ms each" % (frames, every * .977 / frames))
for n, c in H.most_common(45): print("%6.2f  %s" % (c * .977 / frames, n))
