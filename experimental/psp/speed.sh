#!/bin/bash
# speed.sh NAME=EBOOT.PBP...: each PROF=1 program in the same Time Attack at once, at CLOCK=111 (whose frame times are a PSP Go's), its parts' ms (needs about 80 s)
E=$(cd "$(dirname "$0")/.." && pwd)
for a in "$@"; do (
  n=${a%%=*}; REAL=1 CLOCK=${CLOCK:-111} BIN=$(realpath "${a#*=}") JOB=v$n timeout 150 $E/common/race.sh psp ${COURSE:-0} ${T:-75} MT3DX_AUDIO=1 $X > /dev/null 2>&1
  python3 - "$n" $E/psp/build/outv$n/log.txt <<'P'
import re, sys
rows, last = [], None
for l in open(sys.argv[2], errors='replace'):
    m = re.search(r'screen (-?\d+)  frame ([\d.]+) ms \(cpu ([\d.]+), worst ([\d.]+).*of (\d+)\)  draws (\d+)  tris (\d+).*main free (\d+)', l)
    if m: last = m
    elif l.startswith('prof') and last and last[1] == '-1':
        rows.append((last, dict((k, (float(a), float(b))) for k, a, b in re.findall(r'(\w+) ([\d.]+) \(([\d.]+)\)', l))))
rows = rows[1:]
if not rows: print(sys.argv[1], 'no race:', open(sys.argv[2], errors='replace').read()[-300:]); sys.exit()
f = sum(int(r[0][5]) for r in rows); w = lambda g: sum(g(r) * int(r[0][5]) for r in rows) / f
p = rows[0][1]
print(f"{sys.argv[1]:10} frame {w(lambda r: float(r[0][2])):6.1f} cpu {w(lambda r: float(r[0][3])):6.1f} | step {w(lambda r: r[1]['car_update'][0]) / w(lambda r: r[1]['car_update'][1]):5.2f} x{w(lambda r: r[1]['car_update'][1]):.1f} | " +
      ' '.join(f"{k} {w(lambda r: r[1][k][0]):.1f}" for k in p if k != 'car_update') + f" | draws {w(lambda r: int(r[0][6])):.0f} tris {w(lambda r: int(r[0][7])):.0f} worst {max(float(r[0][4]) for r in rows):.0f} free {min(int(r[0][8]) for r in rows)}")
P
) & done; wait
