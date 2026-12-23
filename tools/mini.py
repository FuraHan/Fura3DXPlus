#!/usr/bin/env python3
"""Fura3DXPlus Mini: a smaller copy of the converted data folder, made from it (no arcade dump, no rebuild).

    python3 tools/mini.py [--src output/data] [--out output/mini/data] [--scenery none|half|full] [--cars half|full]
                          [--roads half|full] [--movies] [--night] [--ghosts N] [--bgm-kbps N] [--jobs N] [--check]

  .wpk        cut into zlib blocks (WPZ1, read by src/render.c): lossless
  menu*.bin   every sprite and the animation table zlib-packed: lossless
  meters.bin  every dial zlib-packed (WMZ2): lossless
  --scenery   none (default): the cities' building layers taken out, the other building, tree and sign textures at half
              size (road, walls, rails, faces and UI stay as they are); half: the same with the buildings; full: nothing lossy
  --roads     half (default): the road, wall and asphalt textures and the 32-bit ones (stone walls, fences, shadows) at half
              size too, lane lines and guard rails apart; full: those stay (no effect with --scenery full)
  --cars      half (default): car and wheel textures at half size (number plates stay); full
  --movies    keep the attract and tutorial videos (left out by default)
  --night     keep the night city maps (left out by default: night races use the day map under the night sky)
  --ghosts    Ghost Battle's starter ghosts kept per area (default 20; 0: all)
  --bgm-kbps  re-encode the music at this bitrate (default 64, needs ffmpeg; 0: as it is)
  --check     compare what is in --out with --src (run it with the same options)

Run it again after a change: only the files whose source or options changed are redone. See docs/features/EDITIONS.md."""
import argparse
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import zlib
from concurrent.futures import ProcessPoolExecutor

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "platform", "android"))
from build_apk import ARCADE_ONLY  # noqa: E402

BLOCK = 65536
CITY = re.compile(r"(tokyo|oosaka|hakone|nagoya|fukuoka)(_night)?\.wpk")
# the textures nearest the camera, kept at full size (tools/upscale/mix.py's list)
ROAD = ("asph", "line", "road", "wall", "kabe", "hei", "gaido", "guard", "teibou")
BITS = ((5, 6, 5, 0), (4, 4, 4, 4), (5, 5, 5, 1))  # formats 0, 1, 2: bits from the top, red first (render.c TEX_BITS)


def halve16(px, w, h, fmt):
    """a 16-bit texture at half size, each texel the mean of its 2 x 2 (render.c mip_down)"""
    import numpy as np
    a = np.frombuffer(px, "<u2").reshape(h, w).astype(np.uint32)
    out = np.zeros((h // 2, w // 2), np.uint32)
    shift = 16
    for bits in BITS[fmt]:
        if not bits:
            continue
        shift -= bits
        c = (a >> shift) & ((1 << bits) - 1)
        out |= ((c[0::2, 0::2] + c[0::2, 1::2] + c[1::2, 0::2] + c[1::2, 1::2] + 2) // 4) << shift
    return out.astype("<u2").tobytes()


def halve32(px, w, h):
    """an RGBA8 texture at half size, each byte the mean of its 2 x 2"""
    import numpy as np
    a = np.frombuffer(px, np.uint8).reshape(h, w, 4).astype(np.uint32)
    return ((a[0::2, 0::2] + a[0::2, 1::2] + a[1::2, 0::2] + a[1::2, 1::2] + 2) // 4).astype(np.uint8).tobytes()


def halve_textures(data, spare=lambda name: any(r in name for r in ROAD) or re.match(r"p\d+:", name), deep=False):
    """the pack with its large textures halved (all but those spare() names; RGBA8 ones too when deep), each in its own place
    (the rest of the slot zeroed, so no offset moves)"""
    if data[:3] != b"WPK":
        return data
    out = bytearray(data)
    n_tex, tex_off = struct.unpack_from("<I", data, 4)[0], struct.unpack_from("<I", data, 20)[0]
    slots = {}
    for i in range(n_tex):
        at = tex_off + 64 * i
        name, w, h, fmt, off, size = struct.unpack_from("<48sHHIII", data, at)
        name = name.split(b"\0")[0].decode("latin-1").lower()
        bpp = 4 if fmt == 16 and deep else 2
        keep = ((fmt > 2 and bpp == 2) or w < 256 or h < 256 or w & (w - 1) or h & (h - 1) or size < w * h * bpp
                or spare(name))
        slots.setdefault(off, []).append((at, w, h, fmt, size, bool(keep)))
    for off, users in slots.items():  # (textures may share their pixels: all of them halved, or none)
        if any(u[5] for u in users) or len({u[1:5] for u in users}) != 1:
            continue
        _, w, h, fmt, size, _ = users[0]
        small = halve32(data[off:off + w * h * 4], w, h) if fmt == 16 else halve16(data[off:off + w * h * 2], w, h, fmt)
        out[off:off + size] = small + bytes(size - len(small))
        for u in users:
            struct.pack_into("<HH", out, u[0] + 48, w // 2, h // 2)
            struct.pack_into("<I", out, u[0] + 60, len(small))
    return bytes(out)


def drop_buildings(data):
    """a city pack without its short and long range building layers (chunk groups 1 and 2): their chunks draw nothing, their
    batches keep one vertex and no index, the textures only they use become one texel; all in place"""
    if data[:4] not in (b"WPK2", b"WPK3"):
        return data
    out = bytearray(data)
    n_tex, n_chunk, n_batch = struct.unpack_from("<III", data, 4)
    tex_off, chunk_off, batch_off = struct.unpack_from("<III", data, 20)
    stride, rec = (32, 28) if data[:4] == b"WPK3" else (24, 20)
    dropped = set()
    for i in range(n_chunk):
        at = chunk_off + 36 * i
        first, n, group = struct.unpack_from("<III", data, at + 24)
        if group in (1, 2):
            dropped.update(range(first, first + n))
            struct.pack_into("<I", out, at + 28, 0)
    batches = [struct.unpack_from("<HHIIII", data, batch_off + rec * i) for i in range(n_batch)]
    kept = [b for i, b in enumerate(batches) if i not in dropped]
    kept_vtx, kept_idx = {b[2] for b in kept}, {b[4] for b in kept}
    for i in dropped:
        _, _, vtx, n_vtx, idx, n_idx = batches[i]
        if vtx not in kept_vtx and n_vtx > 1:
            out[vtx + stride:vtx + n_vtx * stride] = bytes((n_vtx - 1) * stride)
        if idx not in kept_idx:
            out[idx:idx + n_idx * 2] = bytes(n_idx * 2)
        struct.pack_into("<I", out, batch_off + rec * i + 8, min(n_vtx, 1))
        struct.pack_into("<I", out, batch_off + rec * i + 16, 0)
    # (gloss and cube textures are named elsewhere in the file: only textures a dropped batch draws are candidates)
    gone = {batches[i][0] for i in dropped} - {b[0] for b in kept}
    slots = {}
    for i in range(n_tex):
        _, _, _, fmt, off, size = struct.unpack_from("<48sHHIII", data, tex_off + 64 * i)
        slots.setdefault(off, []).append((i, fmt, size))
    for off, users in slots.items():
        fmt, size = users[0][1], users[0][2]
        small = 2 if fmt <= 2 else 4 if fmt == 16 else 0
        if not small or size < small or any(u[0] not in gone for u in users):
            continue
        out[off + small:off + size] = bytes(size - small)
        for u in users:
            struct.pack_into("<HH", out, tex_off + 64 * u[0] + 48, 1, 1)
            struct.pack_into("<I", out, tex_off + 64 * u[0] + 60, small)
    return bytes(out)


def shrink(data, what):
    """a pack's lossy step"""
    what, soft = what.removesuffix("-roads"), what.endswith("-roads")
    if what == "wpk-none":
        data = drop_buildings(data)
    if what in ("wpk-half", "wpk-none"):  # (soft: the road and walls and the 32-bit textures too, the lane lines and rails apart)
        return halve_textures(data, lambda name: "line" in name or "guard" in name or re.match(r"p\d+:", name), True) if soft else halve_textures(data)
    if what == "wpk-car":  # (the paints too; the plates' letters stay sharp)
        return halve_textures(data, lambda name: "plate" in name or "number" in name)
    return data


def wpz(data):
    """data as WPZ1, or unchanged where that saves less than a tenth"""
    blocks = []
    for i in range(0, len(data), BLOCK):
        raw = data[i:i + BLOCK]
        z = zlib.compress(raw, 9)
        blocks.append(z if len(z) < len(raw) else raw)
    head = struct.pack("<4sIQI", b"WPZ1", BLOCK, len(data), len(blocks))
    off = [len(head) + 8 * (len(blocks) + 1)]
    for b in blocks:
        off.append(off[-1] + len(b))
    if off[-1] >= len(data) * 0.9:
        return data
    return head + struct.pack("<%dQ" % len(off), *off) + b"".join(blocks)


def unwpz(data):
    if data[:4] != b"WPZ1":
        return data
    _, block, size, n = struct.unpack_from("<4sIQI", data)
    off = struct.unpack_from("<%dQ" % (n + 1), data, 20)
    out = []
    for i in range(n):
        b = data[off[i]:off[i + 1]]
        out.append(b if len(b) == min(block, size - i * block) else zlib.decompress(b))
    out = b"".join(out)
    assert len(out) == size, "WPZ1 size"
    return out


def menu_sprites(data):
    """menu.bin's (or menu_extra.bin's) sprites as (their 8-byte head, their pixels, those as packed or None), and the animation
    table after them, unpacked"""
    assert data[:4] == b"WMN3", "not a WMN3 menu.bin"
    n, at, sprites = struct.unpack_from("<I", data, 4)[0], 8, []
    for _ in range(n):
        head = data[at:at + 8]
        w, h = struct.unpack_from("<HH", head, 4)
        zsize = struct.unpack_from("<I", data, at + 8)[0]
        at += 12
        body = data[at:at + (zsize or w * h * 4)]
        at += len(body)
        sprites.append((head, zlib.decompress(body) if zsize else body, body if zsize else None))
    tail = data[at:]
    if tail[:4] == b"\xff" * 4:
        tail = zlib.decompress(tail[12:12 + struct.unpack_from("<I", tail, 8)[0]])
    return sprites, tail


def menu_pack(data):
    """every sprite zlib-packed, and the animation table after them too (src/anm.c anim_table)"""
    sprites, tail = menu_sprites(data)
    out = [b"WMN3", struct.pack("<I", len(sprites))]
    for head, px, z in sprites:
        z = z or zlib.compress(px, 9)
        if len(z) < len(px):
            out += [head, struct.pack("<I", len(z)), z]
        else:
            out += [head, struct.pack("<I", 0), px]
    z = zlib.compress(tail, 9)
    if len(z) + 12 < len(tail):
        tail = struct.pack("<III", 0xFFFFFFFF, len(tail), len(z)) + z
    return b"".join(out + [tail])


def meters(data):
    """meters.bin (WMT2, or packed WMZ2) as (its head and index, [(w, h, pixels)])"""
    assert data[:4] in (b"WMT2", b"WMZ2"), "not a meters.bin"
    cars, n = struct.unpack_from("<II", data, 4)
    rec = 16 if data[:4] == b"WMZ2" else 12
    # (the index's size is meterdb.h's: it ends where the table begins, which the first sprite's place gives)
    table = next(at for at in range(12, len(data) - rec, 2)
                 if struct.unpack_from("<I", data, at + 8)[0] == at + rec * n)
    out = []
    for i in range(n):
        w, h, off = struct.unpack_from("<III", data, table + rec * i)
        zsize = struct.unpack_from("<I", data, table + rec * i + 12)[0] if rec == 16 else 0
        body = data[off:off + (zsize or w * h * 4)]
        out.append((w, h, zlib.decompress(body) if zsize else body))
    return data[4:table], out


def meters_pack(data):
    """meters.bin with every sprite zlib-packed (WMZ2, src/hud.c meters_index)"""
    head, sprites = meters(data)
    at = 4 + len(head) + 16 * len(sprites)
    table, bodies = [], []
    for w, h, px in sprites:
        z = zlib.compress(px, 9)
        zsize, body = (len(z), z) if len(z) < len(px) else (0, px)
        table.append(struct.pack("<IIII", w, h, at, zsize))
        bodies.append(body)
        at += len(body)
    return b"".join([b"WMZ2", head] + table + bodies)


def ghosts(data):
    """ghosts.bin as [(its 80-byte record, its run)] (tools/ghostpack.py)"""
    assert data[:4] == b"MGG1", "not a ghosts.bin"
    n = struct.unpack_from("<I", data, 8)[0]
    out = []
    for i in range(n):
        r = data[12 + 80 * i:92 + 80 * i]
        at, size = struct.unpack_from("<II", r, 48)
        out.append((r, data[at:at + size]))
    return out


def ghosts_cut(data, keep):
    """ghosts.bin with at most keep runs an area, spread evenly through the file's order"""
    areas = {}
    for i, (r, _) in enumerate(ghosts(data)):
        areas.setdefault(r[18], []).append(i)
    chosen = sorted(i for v in areas.values() for i in (v if len(v) <= keep else [v[k * len(v) // keep] for k in range(keep)]))
    every = ghosts(data)
    at = 12 + 80 * len(chosen)
    recs, runs = [], []
    for i in chosen:
        r, run = every[i]
        recs.append(r[:48] + struct.pack("<I", at) + r[52:])
        runs.append(run)
        at += len(run)
    return b"".join([data[:8], struct.pack("<I", len(chosen))] + recs + runs)


def kind(rel, opts):
    """what is done to a file, with the options that change the result"""
    if rel.endswith(".wpk"):
        if opts["scenery"] != "full" and CITY.fullmatch(rel):
            return "wpk-" + opts["scenery"] + ("-roads" if opts["roads"] == "half" and opts["scenery"] != "full" else "")
        return "wpk-car" if opts["cars"] == "half" and rel.startswith(("cars/", "wheels/")) else "wpk"
    if rel in ("menu.bin", "menu_extra.bin"):
        return "menu2"
    if rel == "meters.bin":
        return "meters"
    if opts["ghosts"] and rel == "ghosts.bin":
        return "ghosts-%d" % opts["ghosts"]
    if opts["bgm_kbps"] and rel.startswith("sound/bgm/") and rel.endswith(".ogg"):
        return "ogg-%d" % opts["bgm_kbps"]
    return "copy"


def seconds(path):
    return float(subprocess.check_output(["ffprobe", "-v", "error", "-show_entries", "format=duration", "-of", "csv=p=0", path]))


def convert(job):
    src, dst, what = job
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    tmp = dst + ".part"
    if what == "copy":
        shutil.copyfile(src, tmp)
    elif what.startswith("ogg-"):
        subprocess.run(["ffmpeg", "-y", "-v", "error", "-i", src, "-map_metadata", "0", "-c:a", "libvorbis", "-b:a", what[4:] + "k",
                        "-f", "ogg", tmp], check=True)
        # the track loops whole, so its length has to stay; a bigger result is no use
        if abs(seconds(tmp) - seconds(src)) > 0.05 or os.path.getsize(tmp) >= os.path.getsize(src):
            shutil.copyfile(src, tmp)
    else:
        with open(src, "rb") as f:
            data = f.read()
        if what == "menu2":
            data = menu_pack(data)
        elif what == "meters":
            data = meters_pack(data)
        elif what.startswith("ghosts-"):
            data = ghosts_cut(data, int(what[7:]))
        else:
            data = wpz(shrink(data, what))
        with open(tmp, "wb") as f:
            f.write(data)
    os.replace(tmp, dst)


def check(job):
    """None, or what is wrong with dst"""
    src, dst, what = job
    with open(src, "rb") as f:
        a = f.read()
    with open(dst, "rb") as f:
        b = f.read()
    if what == "menu2":
        (s, t), (s2, t2) = menu_sprites(a), menu_sprites(b)
        ok = [x[:2] for x in s] == [x[:2] for x in s2] and t == t2
    elif what == "meters":
        ok = meters(a) == meters(b)
    elif what.startswith("ghosts-"):
        all_runs = {r[:48] + r[52:]: run for r, run in ghosts(a)}
        ok = all(all_runs.get(r[:48] + r[52:]) == run for r, run in ghosts(b))
    elif what.startswith("ogg-"):
        ok = abs(seconds(dst) - seconds(src)) <= 0.05
    elif what == "copy":
        ok = a == b
    else:
        ok = unwpz(b) == shrink(a, what)
    return None if ok else "%s differs from %s" % (dst, src)


def data_files(src, movies=True, night=True):
    """the data folder's files Mini keeps, by their path in it: not the saves, logs, the arcade's own files, or the .m4a twins of
    the .ogg music (the movies of both kinds stay: the APK leaves the .wmv out itself)"""
    for dp, dn, fn in os.walk(src):
        rel = os.path.relpath(dp, src).replace(os.sep, "/")
        at = lambda name: name if rel == "." else rel + "/" + name
        dn[:] = sorted(d for d in dn if d not in ("save", "save-run") and at(d) not in ARCADE_ONLY)
        for f in sorted(fn):
            if at(f) in ARCADE_ONLY or at(f) == "build-info.json" or f.endswith((".log", ".part")) or (f.endswith(".m4a") and f[:-4] + ".ogg" in fn) \
                    or (not movies and f.endswith((".mp4", ".wmv"))) \
                    or (not night and rel == "." and f.endswith("_night.wpk") and CITY.fullmatch(f)):
                continue
            yield at(f)


def report(src, out, files, kept):
    groups = {}
    for rel in files:
        g = rel.split("/")[0] if "/" in rel else ("*.wpk" if rel.endswith(".wpk") else rel if rel in ("menu.bin", "menu_extra.bin", "meters.bin", "ghosts.bin") else "other files")
        a = groups.setdefault(g, [0, 0])
        a[0] += os.path.getsize(os.path.join(src, rel))
        a[1] += os.path.getsize(os.path.join(out, rel)) if rel in kept else 0
    for g, (a, b) in sorted(groups.items(), key=lambda x: -x[1][0]):
        print("  %-14s %7.0f MB -> %6.0f MB" % (g, a / 1e6, b / 1e6))
    print("  %-14s %7.0f MB -> %6.0f MB" % ("total", sum(v[0] for v in groups.values()) / 1e6, sum(v[1] for v in groups.values()) / 1e6))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--src", default=os.path.join(ROOT, "output", "data"))
    ap.add_argument("--out", default=os.path.join(ROOT, "output", "mini", "data"))
    ap.add_argument("--scenery", choices=("half", "full", "none"), default="none")
    ap.add_argument("--cars", choices=("full", "half"), default="half")
    ap.add_argument("--roads", choices=("half", "full"), default="half", help="road, wall and 32-bit city textures at half size too (not with --scenery full)")
    ap.add_argument("--movies", action=argparse.BooleanOptionalAction, default=False)
    ap.add_argument("--night", action=argparse.BooleanOptionalAction, default=False)
    ap.add_argument("--ghosts", type=int, default=20, help="starter ghosts kept per area (0: all)")
    ap.add_argument("--bgm-kbps", type=int, default=64, help="music bitrate (0: as it is)")
    ap.add_argument("--jobs", type=int, default=os.cpu_count() or 4)
    ap.add_argument("--check", action="store_true")
    a = ap.parse_args()
    src, out = os.path.realpath(a.src), os.path.realpath(a.out)
    if not os.path.isfile(os.path.join(src, "menu.bin")):
        sys.exit("mini.py: no converted data in %s (run the data step of setup first)" % src)
    if os.path.commonpath((src, out)) in (src, out):
        sys.exit("mini.py: --out must be a folder apart from --src")
    if a.scenery != "full" or a.cars == "half":
        try:
            import numpy  # noqa: F401
        except ImportError:
            sys.exit("mini.py: halving textures needs numpy (run it with .super3dx/venv/bin/python, or use --scenery full)")
    opts = {"scenery": a.scenery, "cars": a.cars, "roads": a.roads, "movies": a.movies, "night": a.night, "ghosts": a.ghosts, "bgm_kbps": a.bgm_kbps}
    files = list(data_files(src, a.movies, a.night))
    jobs = [(os.path.join(src, rel), os.path.join(out, rel), kind(rel, opts)) for rel in files]

    with ProcessPoolExecutor(a.jobs) as pool:
        if a.check:
            bad = [e for e in pool.map(check, jobs) if e]
            sys.exit("\n".join(bad) if bad else print("checked %d files: all good" % len(jobs)))
        stamp_path = os.path.join(out, "mini.json")
        try:
            with open(stamp_path) as f:
                old = json.load(f)["files"]
        except (OSError, ValueError, KeyError):
            old = {}
        new, todo = {}, []
        for rel, job in zip(files, jobs):
            st = os.stat(job[0])
            new[rel] = [st.st_size, st.st_mtime_ns, job[2]]
            if old.get(rel) != new[rel] or not os.path.isfile(job[1]):
                todo.append(job)
        for rel in set(old) - set(new):  # (gone from the source: gone from the copy)
            if os.path.isfile(os.path.join(out, rel)):
                os.remove(os.path.join(out, rel))
        print("%s -> %s: %d of %d files to do" % (src, out, len(todo), len(files)))
        for i, _ in enumerate(pool.map(convert, todo), 1):
            if i % 50 == 0:
                print("  %d/%d" % (i, len(todo)), flush=True)
    os.makedirs(out, exist_ok=True)
    with open(stamp_path, "w") as f:
        json.dump({"options": opts, "files": new}, f)
    report(src, out, list(data_files(src)), set(files))


if __name__ == "__main__":
    main()
