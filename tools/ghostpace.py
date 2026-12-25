#!/usr/bin/env python3
"""What the real 3DX+ players in ghosts.bin drive: the yardstick for the CPU drivers (src/ai.c, docs/features/AI_NPC.md).

    ghostpace.py [--data output/data] [LOG ...]

Per start: the average speed over the first 120 s (middle run, best tenth) of the full tunes and the power steps of the five fastest; then the
speed through bends by radius. With logs of benchmark races (MT3DX_AI_LOG=1 ... MT3DX_BENCH_SECS=120, docs/TESTING.md): each level's share of it.
"""
import argparse
import collections
import re
import struct
import zlib

import numpy as np

SECS, HZ = 120, 20
RADII = (250, 200, 160, 125, 100, 80, 60, 45, 35, 28)


def runs(path):
    """(start, power, handling, odo m, speed m/s, heading rad) of each run: 48 bytes a sample, stored as byte differences column by column"""
    f = open(path, 'rb').read()
    head = struct.Struct('<II5H4BH12BHHIBBHIII20x')
    for i in range(struct.unpack_from('<I', f, 8)[0]):
        r = head.unpack_from(f, 12 + head.size * i)
        raw = zlib.decompress(f[r[30]:r[30] + r[31]])
        skip = struct.unpack_from('<i', raw, 4)[0]
        n = struct.unpack_from('<i', raw, 20 + 4 * skip)[0]
        b = np.cumsum(np.frombuffer(raw, np.uint8, 48 * n, 24 + 4 * skip).astype(np.uint32)).astype(np.uint8).reshape(48, n).T
        col = lambda at, size, kind: b[:, at:at + size].copy().view(kind)[:, 0].astype(float)
        yield r[8], r[20], r[21], col(0, 4, '<f4') / 1000, col(12, 4, '<f4') / 1000, np.unwrap(col(18, 2, '<u2') * 2 * np.pi / 65536)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--data', default='output/data')
    ap.add_argument('logs', nargs='*')
    a = ap.parse_args()
    full = [g for g in runs(a.data + '/ghosts.bin') if g[1] + g[2] >= 33]
    pace, middle = collections.defaultdict(list), {}
    for start, power, _, _, v, _ in full:
        pace[start].append((v[:SECS * HZ].mean() * 3.6, power))
    print('start  runs  middle  best tenth  power steps of the five fastest')
    for start in sorted(pace):
        v = [p[0] for p in pace[start]]
        middle[start] = np.median(v)
        print('%5d %5d %7.0f %11.0f  %s' % (start, len(v), middle[start], np.percentile(v, 90), [p[1] for p in sorted(pace[start])[:-6:-1]]))

    bends = collections.defaultdict(list)
    for *_, odo, v, yaw in full:
        w = HZ // 2  # (the turn over half a second, the middle of it)
        way = np.maximum(v[w // 2:-(w // 2)] * w / HZ, 1)
        k = np.abs(yaw[w:] - yaw[:-w]) / way
        for hi, lo in zip(RADII, RADII[1:]):
            m = (k > 1 / hi) & (k <= 1 / lo) & (v[w // 2:-(w // 2)] > 15)
            bends[hi, lo] += list(v[w // 2:-(w // 2)][m] * 3.6)
    print('\nbend radius m   middle  fast tenth  km/h')
    for (hi, lo), v in bends.items():
        if len(v) > 50:
            print('%6d to %3d %8.0f %11.0f' % (hi, lo, np.median(v), np.percentile(v, 90)))

    share = collections.defaultdict(list)
    for path in a.logs:
        t = open(path, errors='replace').read()
        start = re.search(r'local mp: started .*?ramp (\d+)', t)
        for g in re.findall(r'ai_bench t=%ds .*?diff=(\w+) .*?avg=([\d.]+)' % SECS, t) if start else ():
            share[g[0]].append(float(g[1]) / middle[int(start[1])])
    for level, v in sorted(share.items(), key=lambda s: np.mean(s[1])):
        print('%-7s %5.1f %% of the middle run (%d races)' % (level, 100 * np.mean(v), len(v)))


if __name__ == '__main__':
    main()
