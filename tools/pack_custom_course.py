#!/usr/bin/env python3
"""pack_custom_course.py: build a Fura3DXPlus DLC course (.F3DLC), docs/features/CUSTOM_COURSES.md.

  Tier A, a stretch of a stock city's road (no 3D data, a manifest only):
    python3 tools/pack_custom_course.py --tier-a out.F3DLC --id c1_sprint --name "C1 Sprint" \
        --city tokyo --area 28 --start-m 1535 --length-m 3000 [--night] [--traffic]

  Tier B, a scratch-built track (a .glb / .obj road + walls, and a route of gates):
    python3 tools/pack_custom_course.py road.glb out.F3DLC --id my_track --name "My Track" --track route.json
      route.json: { "laps": 3, "gates": [ { "pos": [x, y, z], "yaw": deg, "width": m }, ... ] }
      (metres; yaw 0 = +z, 90 = +x; gate 0 is the start / finish line; laps 0 = point to point)

  An original sample circuit (procedural geometry and textures only):
    python3 tools/pack_custom_course.py --make-sample out.F3DLC
"""
import argparse
import json
import math
import os
import sys
import zipfile

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pack_custom_map as pcm  # the WPK2 / WCL2 writers, the mesh loaders and the generators' helpers

CITIES = ("tokyo", "osaka", "hakone", "nagoya", "fukuoka")


def check_route(route):
    laps, gates = route.get("laps", 0), route.get("gates", [])
    if not 0 <= laps <= 20:
        raise SystemExit("Error: laps must be 0..20")
    if not 2 <= len(gates) <= 32:
        raise SystemExit("Error: a track needs 2..32 gates")
    for i, g in enumerate(gates):
        if len(g.get("pos", [])) != 3 or g.get("width", 16.0) <= 0:
            raise SystemExit(f"Error: gate {i} needs pos [x, y, z] and a width > 0")
    return {"laps": int(laps), "gates": [{"pos": [round(float(v), 2) for v in g["pos"]], "yaw": round(float(g.get("yaw", 0.0)), 1),
                                          "width": round(float(g.get("width", 16.0)), 1)} for g in gates]}


def up_quad(pos, uv, rgba, idx, p0, p1, p2, p3, uvs=(1.0, 1.0)):
    """A quad whose face looks up (a drivable ground triangle for WCL2), whichever way the corners were given."""
    n = np.cross(np.subtract(p1, p0), np.subtract(p2, p0))
    if n[1] < 0:
        p0, p1, p2, p3 = p0, p3, p2, p1
    pcm.add_quad(pos, uv, rgba, idx, p0, p1, p2, p3, uvs)


def make_sample_circuit():
    """'Fura Test Circuit': a rounded closed loop of about 2.4 km, 16 m wide, one hill, a banked corner, walls both sides, 8 gates."""
    textures = {n: pcm.make_procedural_tex(n, 128) for n in ("asphalt", "dirt", "wall", "ramp")}
    N, A, B, W = 240, 500.0, 260.0, 16.0
    def centre(t):  # counter-clockwise, y 0 at the start, one hill of 6 m, a slow dip
        a = 2 * math.pi * t
        return np.array([A * math.cos(a) - A, 3.0 - 3.0 * math.cos(2 * a) + 3.0 * math.sin(a), B * math.sin(a)])
    pts = [centre(i / N) for i in range(N + 1)]
    fwd, side = [], []
    for i in range(N + 1):
        d = pts[(i + 1) % N] - pts[(i - 1) % N]
        d[1] = 0.0
        d /= np.linalg.norm(d)
        fwd.append(d)
        side.append(np.array([d[2], 0.0, -d[0]]))  # to the right of travel
    # curvature -> the bank: the outside of a bend 1.2 m high at the tightest
    bank = []
    for i in range(N + 1):
        f0, f1 = fwd[(i - 1) % N], fwd[(i + 1) % N]
        turn = f0[0] * f1[2] - f0[2] * f1[0]
        bank.append(float(np.clip(turn * 90.0, -1.2, 1.2)))
    road, wall_o, wall_i = ([], [], [], []), ([], [], [], []), ([], [], [], [])
    grass = ([], [], [], [])
    stripe = ([], [], [], [])
    for i in range(N):
        j = i + 1
        r0, l0 = pts[i] + side[i] * W / 2, pts[i] - side[i] * W / 2
        r1, l1 = pts[j] + side[j] * W / 2, pts[j] - side[j] * W / 2
        r0[1] += bank[i] * 0.5; l0[1] -= bank[i] * 0.5; r1[1] += bank[j] * 0.5; l1[1] -= bank[j] * 0.5
        up_quad(*road, l0, r0, r1, l1, (1.0, 2.0))
        for (a, b, c, d, store) in ((r0, r1, side[i], side[j], wall_o), (l0, l1, -side[i], -side[j], wall_i)):
            o0, o1 = a + c * 0.6, b + d * 0.6
            h = np.array([0, 1.6, 0])
            for faces in ((a, b, b + h, a + h), (b, a, a + h, b + h)):  # a wall seen from either side
                pcm.add_quad(*store, *faces, (2.0, 0.5))
            pcm.add_quad(*store, a + h, b + h, o1 + h, o0 + h, (0.2, 0.2))
        if i % 3 == 0:  # the run-off: a dirt skirt each side, below the road's edge
            for s in (1, -1):
                e0, e1 = pts[i] + side[i] * s * (W / 2 + 0.6), pts[j] + side[j] * s * (W / 2 + 0.6)
                o0, o1 = e0 + side[i] * s * 14.0, e1 + side[j] * s * 14.0
                for q in (e0, e1, o0, o1):
                    q[1] = min(q[1], pts[i][1]) - 0.3
                up_quad(*grass, e0, e1, o1, o0, (1.0, 1.0))
    # a start line stripe across gate 0
    s0 = pts[0] + np.array([0, 0.04, 0])
    f, sd = fwd[0], side[0]
    up_quad(*stripe, s0 - sd * W / 2 - f * 1.5, s0 + sd * W / 2 - f * 1.5, s0 + sd * W / 2 + f * 1.5, s0 - sd * W / 2 + f * 1.5, (8.0, 1.0))
    def mesh(name, tex, group, d):
        return {"name": name, "tex": tex, "flags": 0, "group": group, "pos": d[0], "uv": d[1], "rgba": d[2], "idx": d[3]}
    meshes = [mesh("ROAD_circuit", "asphalt", 0, road), mesh("DIRT_runoff", "dirt", 0, grass), mesh("ROAD_start", "ramp", 0, stripe),
              mesh("WALL_outer", "wall", 1, wall_o), mesh("WALL_inner", "wall", 1, wall_i)]
    gates = []
    for k in range(8):
        i = k * N // 8
        yaw = math.degrees(math.atan2(fwd[i][0], fwd[i][2]))
        gates.append({"pos": [pts[i][0], pts[i][1], pts[i][2]], "yaw": yaw, "width": W + 4.0})
    spawns = [{"name": "Start", "pos": [round(float(v), 2) for v in pts[0] - fwd[0] * 15.0], "yaw": round(math.degrees(math.atan2(fwd[0][0], fwd[0][2])), 1)}]
    return meshes, textures, spawns, {"laps": 3, "gates": gates}


def write_pack(out, pack_id, manifest, files):
    with zipfile.ZipFile(out, "w", compression=zipfile.ZIP_DEFLATED) as zf:
        zf.writestr(f"{pack_id}/manifest.json", json.dumps(manifest, indent=2))
        for src, name in files:
            zf.write(src, f"{pack_id}/{name}")
            os.remove(src)
    print(f"[pack_custom_course] Wrote {out} ({os.path.getsize(out) / 1024.0:.1f} KB)")


def main():
    ap = argparse.ArgumentParser(description="Pack a Fura3DXPlus DLC course (.F3DLC): Tier A route or Tier B track.")
    ap.add_argument("input", nargs="?", help="Tier B: the road .glb / .obj (omit with --tier-a or --make-sample)")
    ap.add_argument("output", help="Output .F3DLC path")
    ap.add_argument("--tier-a", action="store_true", help="a route on a stock city: a manifest only")
    ap.add_argument("--make-sample", action="store_true", help="write the sample circuit")
    ap.add_argument("--id", default="")
    ap.add_argument("--name", default="")
    ap.add_argument("--author", default="FuraHan")
    ap.add_argument("--desc", default="Custom course.")
    ap.add_argument("--city", default="tokyo", choices=CITIES)
    ap.add_argument("--area", type=int, default=0, help="Tier A: EAreaId (1..73), in --city")
    ap.add_argument("--start-m", type=float, default=0.0)
    ap.add_argument("--length-m", type=float, default=0.0)
    ap.add_argument("--night", action="store_true")
    ap.add_argument("--traffic", action="store_true")
    ap.add_argument("--track", default="", help="Tier B: route.json (laps + gates)")
    ap.add_argument("--chunk", type=float, default=200.0)
    ap.add_argument("--cell", type=float, default=40.0)
    ap.add_argument("--kill-y", type=float, default=-20.0)
    args = ap.parse_args()

    if args.tier_a:
        if not 1 <= args.area <= 73 or args.length_m <= 100.0:
            raise SystemExit("Error: --tier-a needs --area 1..73 and --length-m > 100")
        pid = args.id or "route_%d" % args.area
        man = {"id": pid, "name": args.name or pid, "author": args.author, "version": "1.0.0", "type": "course", "description": args.desc,
               "capabilities": ["course"], "city": args.city, "area_id": args.area, "start_m": args.start_m, "length_m": args.length_m,
               "time_of_day": "night" if args.night else "day", "traffic": "on" if args.traffic else "off"}
        with zipfile.ZipFile(args.output, "w", compression=zipfile.ZIP_DEFLATED) as zf:
            zf.writestr(f"{pid}/manifest.json", json.dumps(man, indent=2))
        print(f"[pack_custom_course] Wrote Tier A {args.output}")
        return

    if args.make_sample:
        pid, name = args.id or "fura_test_circuit", args.name or "Fura Test Circuit"
        meshes, textures, spawns, route = make_sample_circuit()
        desc = "An original 2.4 km test circuit: a hill, a banked bend, walls, 3 laps."
    else:
        if not args.input or not os.path.isfile(args.input) or not os.path.isfile(args.track):
            raise SystemExit("Error: Tier B needs an input .glb/.obj and --track route.json (or use --tier-a / --make-sample)")
        stem = os.path.splitext(os.path.basename(args.input))[0]
        pid = args.id or "".join(c if c.isalnum() or c in "_-" else "_" for c in stem.lower())
        name, desc = args.name or stem.replace("_", " ").title(), args.desc
        ext = os.path.splitext(args.input)[1].lower()
        meshes, textures = pcm.load_obj(args.input) if ext == ".obj" else pcm.load_glb(args.input)
        route = json.load(open(args.track, encoding="utf-8"))
        g0 = route["gates"][0]
        spawns = [{"name": "Start", "pos": g0["pos"], "yaw": g0.get("yaw", 0.0)}]
    route = check_route(route)

    tmp = [args.output + s for s in (".map.wpk", ".map.wcl", ".minimap.png")]
    pcm.write_wpk2(tmp[0], meshes, textures, chunk_m=args.chunk)
    stats, bounds, ground = pcm.build_wcl2(tmp[1], meshes, cell_m=args.cell)
    pcm.render_minimap(tmp[2], ground, bounds, size=512)
    man = {"id": pid, "name": name, "author": args.author, "version": "1.0.0", "type": "course", "description": desc,
           "capabilities": ["course"], "wpk_day": "map.wpk", "wcl": "map.wcl", "minimap": "minimap.png",
           "minimap_bounds": [round(x, 2) for x in bounds], "kill_y": args.kill_y, "spawns": spawns, "track": route}
    print(f"[pack_custom_course] {name}: {stats['ground']} ground tris, {stats['wall']} wall tris, {len(route['gates'])} gates, {route['laps']} laps")
    write_pack(args.output, pid, man, list(zip(tmp, ("map.wpk", "map.wcl", "minimap.png"))))


if __name__ == "__main__":
    main()
