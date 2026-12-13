#!/usr/bin/env python3
"""Analyze and compare Switch benchmark CSVs produced by Fura3DXPlus-debug.nro.

Usage:
    # Single baseline report (Stage 0 — Mesa bottleneck analysis):
    python3 tools/compare_switch_perf.py bench_mesa.csv

    # Side-by-side A/B comparison (Stage 3 — Mesa vs deko3d):
    python3 tools/compare_switch_perf.py bench_mesa.csv bench_deko3d.csv
"""
import csv
import math
import sys
from collections import defaultdict


def pct(vals, p):
    if not vals:
        return 0.0
    s = sorted(vals)
    idx = min(len(s) - 1, max(0, int(math.floor((p / 100.0) * (len(s) - 1)))))
    return s[idx]


def load_csv(path, warmup_frames=120):
    by_scen = defaultdict(list)
    backend = "unknown"
    with open(path, newline="", encoding="utf-8") as f:
        for row in csv.DictReader(f):
            backend = row.get("backend", backend)
            frame = int(row["frame"])
            if frame <= warmup_frames:
                continue
            by_scen[row["scenario"]].append({
                "dt": float(row["dt_ms"]),
                "phys": float(row["phys_ms"]),
                "draw": float(row["draw_ms"]),
                "swap": float(row["swap_ms"]),
                "steps": int(row["steps"]),
                "w": int(row["fb_w"]),
                "h": int(row["fb_h"]),
            })
    return backend, by_scen


def summarize(rows):
    n = len(rows)
    dts = [r["dt"] for r in rows]
    physs = [r["phys"] for r in rows]
    draws = [r["draw"] for r in rows]
    swaps = [r["swap"] for r in rows]
    avg_dt = sum(dts) / n
    avg_phys = sum(physs) / n
    avg_draw = sum(draws) / n
    avg_swap = sum(swaps) / n
    slow = sum(1 for d in dts if d > 17.5)
    return {
        "n": n,
        "res": "%dx%d" % (rows[0]["w"], rows[0]["h"]),
        "fps": 1000.0 / avg_dt if avg_dt > 0.001 else 0.0,
        "dt_avg": avg_dt,
        "dt_p95": pct(dts, 95),
        "phys_avg": avg_phys,
        "phys_p95": pct(physs, 95),
        "draw_avg": avg_draw,
        "draw_p95": pct(draws, 95),
        "draw_p99": pct(draws, 99),
        "swap_avg": avg_swap,
        "slow_n": slow,
        "slow_pct": 100.0 * slow / n,
    }


def verdict(st):
    cpu_work = st["phys_avg"] + st["draw_avg"]
    draw_share = (100.0 * st["draw_avg"] / cpu_work) if cpu_work > 0.01 else 0.0
    if st["draw_avg"] >= 5.5 or (st["slow_pct"] >= 5.0 and draw_share >= 45.0):
        return "HIGH deko3d payoff (draw CPU is %.1f ms, %.0f%% of CPU work)" % (st["draw_avg"], draw_share)
    if st["draw_avg"] >= 3.0:
        return "MODERATE deko3d payoff (draw CPU %.1f ms, %.0f%% of CPU work; also saves ~10 MB NRO + shader stutter)" % (st["draw_avg"], draw_share)
    return "LOW FPS payoff (phys %.1f ms dominates; draw is only %.1f ms — deko3d still saves ~10 MB NRO + stutter)" % (st["phys_avg"], st["draw_avg"])


def print_single(backend, by_scen):
    print("\n=== Fura3DXPlus Switch Perf Baseline [%s] ===" % backend)
    if not by_scen:
        print("  (No post-warmup frames found — try a longer run or --warmup 0)")
        return
    for scen, rows in by_scen.items():
        st = summarize(rows)
        print("\n[%s] (%s, %d frames)" % (scen, st["res"], st["n"]))
        print("  FPS        : %5.1f  (dt avg %5.2f ms, p95 %5.2f ms, slow>17.5ms: %d / %.1f%%)" % (
            st["fps"], st["dt_avg"], st["dt_p95"], st["slow_n"], st["slow_pct"]))
        print("  phys_ms    : avg %5.2f ms  | p95 %5.2f ms" % (st["phys_avg"], st["phys_p95"]))
        print("  draw_ms    : avg %5.2f ms  | p95 %5.2f ms | p99 %5.2f ms" % (st["draw_avg"], st["draw_p95"], st["draw_p99"]))
        print("  swap_ms    : avg %5.2f ms" % st["swap_avg"])
        print("  Verdict    : %s" % verdict(st))


def print_compare(b1, s1, b2, s2):
    print("\n=== Fura3DXPlus Switch Perf A/B: %s vs %s ===" % (b1, b2))
    scens = list(dict.fromkeys(list(s1.keys()) + list(s2.keys())))
    for scen in scens:
        if scen not in s1 or scen not in s2:
            print("\n[%s] present in only one CSV — skipping comparison" % scen)
            continue
        a, b = summarize(s1[scen]), summarize(s2[scen])
        draw_delta = b["draw_avg"] - a["draw_avg"]
        draw_pct = (-100.0 * draw_delta / a["draw_avg"]) if a["draw_avg"] > 0.01 else 0.0
        fps_delta = b["fps"] - a["fps"]
        print("\n[%s] (%s -> %s)" % (scen, a["res"], b["res"]))
        print("  Metric      | %-12s | %-12s | Delta" % (b1, b2))
        print("  ------------+--------------+--------------+-----------------------")
        print("  FPS         | %10.1f   | %10.1f   | %+.1f FPS" % (a["fps"], b["fps"], fps_delta))
        print("  dt avg (ms) | %10.2f   | %10.2f   | %+.2f ms" % (a["dt_avg"], b["dt_avg"], b["dt_avg"] - a["dt_avg"]))
        print("  phys (ms)   | %10.2f   | %10.2f   | %+.2f ms" % (a["phys_avg"], b["phys_avg"], b["phys_avg"] - a["phys_avg"]))
        print("  draw (ms)   | %10.2f   | %10.2f   | %+.2f ms (%+.1f%% faster)" % (a["draw_avg"], b["draw_avg"], draw_delta, draw_pct))
        print("  draw p95    | %10.2f   | %10.2f   | %+.2f ms" % (a["draw_p95"], b["draw_p95"], b["draw_p95"] - a["draw_p95"]))
        print("  swap (ms)   | %10.2f   | %10.2f   | %+.2f ms" % (a["swap_avg"], b["swap_avg"], b["swap_avg"] - a["swap_avg"]))
        print("  slow (>17.5)| %9.1f%%   | %9.1f%%   | %+.1f pp" % (a["slow_pct"], b["slow_pct"], b["slow_pct"] - a["slow_pct"]))


def main():
    args = sys.argv[1:]
    warmup = 120
    if "--warmup" in args:
        i = args.index("--warmup")
        warmup = int(args[i + 1])
        args = args[:i] + args[i + 2:]
    if len(args) == 1:
        b1, s1 = load_csv(args[0], warmup)
        print_single(b1, s1)
    elif len(args) == 2:
        b1, s1 = load_csv(args[0], warmup)
        b2, s2 = load_csv(args[1], warmup)
        print_compare(b1, s1, b2, s2)
    else:
        sys.exit(__doc__)


if __name__ == "__main__":
    main()
