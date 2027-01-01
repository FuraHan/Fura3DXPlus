#!/usr/bin/env python3
"""pack_custom_map.py — Convert .glb / .obj 3D maps (or generate a sample open-world sandbox)
into a ready-to-play Fura3DXPlus .F3DLC archive with:
  - Spatial-chunked WPK2 visuals (map.wpk)
  - Automatic normal-based WCL2 spatial-grid collision (map.wcl)
  - Auto-rendered orthographic 512x512 minimap (minimap.png)
  - Unified manifest.json (supports capabilities: ["freeroam"] or ["freeroam", "course"])

Usage:
  python3 tools/pack_custom_map.py --make-sample output/dlc_packs/fura_sandbox.F3DLC
  python3 tools/pack_custom_map.py input.obj output.F3DLC --id my_map --name "My Open Map"
  python3 tools/pack_custom_map.py input.glb output.F3DLC --id big_city --name "Big City" --spawns spawns.json
"""
import argparse
import io
import json
import math
import os
import struct
import sys
import zipfile
import zlib
from collections import defaultdict

import numpy as np
from PIL import Image, ImageDraw

DU_PER_M = 10.0  # Fura3DXPlus display units: 10 units = 1 meter

COL_KIND_GROUND = 0
COL_KIND_WALL   = 1

COL_SURF_ASPHALT = 0
COL_SURF_DIRT    = 1
COL_SURF_GRASS   = 2
COL_SURF_CURB    = 3
COL_SURF_WATER   = 4

IGNORE_COL_TOKENS = (
    "nocol", "leaf", "leaves", "foliage", "bush", "shrub", "grass_card",
    "wire", "cable", "lamp_glow", "halo", "flare", "sky", "cloud", "decal",
)


def classify_surface(name: str) -> int:
    low = (name or "").lower()
    if any(k in low for k in ("water", "ocean", "sea", "river", "lake")):
        return COL_SURF_WATER
    if any(k in low for k in ("dirt", "sand", "gravel", "mud", "trail", "offroad")):
        return COL_SURF_DIRT
    if any(k in low for k in ("grass", "lawn", "park", "meadow")):
        return COL_SURF_GRASS
    if any(k in low for k in ("curb", "kerb", "sidewalk", "pavement")):
        return COL_SURF_CURB
    return COL_SURF_ASPHALT


def should_skip_collision(name: str) -> bool:
    low = (name or "").lower()
    return any(tok in low for tok in IGNORE_COL_TOKENS)


def force_wall_collision(name: str) -> bool:
    low = (name or "").lower()
    return low.startswith("wall_") or "barrier" in low or "guardrail" in low


def make_procedural_tex(kind: str, size: int = 128) -> Image.Image:
    """Create crisp procedural textures for the built-in sample sandbox or untextured meshes."""
    img = Image.new("RGBA", (size, size), (120, 120, 120, 255))
    dr = ImageDraw.Draw(img)
    rng = np.random.default_rng(zlib.crc32(kind.encode()))  # (not hash(): that one differs on every run)
    if kind == "asphalt":
        arr = np.zeros((size, size, 4), dtype=np.uint8)
        noise = rng.integers(-10, 11, size=(size, size))
        base = np.clip(58 + noise, 36, 84).astype(np.uint8)
        arr[:, :, 0] = base
        arr[:, :, 1] = base
        arr[:, :, 2] = np.clip(base.astype(int) + 4, 0, 255).astype(np.uint8)
        arr[:, :, 3] = 255
        img = Image.fromarray(arr, "RGBA")
        dr = ImageDraw.Draw(img)
        dr.rectangle([0, 0, 3, size - 1], fill=(215, 215, 215, 255))
        dr.rectangle([size - 4, 0, size - 1, size - 1], fill=(215, 215, 215, 255))
        for y in range(8, size, 32):
            dr.rectangle([size // 2 - 2, y, size // 2 + 1, y + 16], fill=(235, 195, 65, 255))
    elif kind == "plaza":
        arr = np.zeros((size, size, 4), dtype=np.uint8)
        noise = rng.integers(-8, 9, size=(size, size))
        base = np.clip(78 + noise, 55, 105).astype(np.uint8)
        arr[:, :, 0] = base
        arr[:, :, 1] = base
        arr[:, :, 2] = np.clip(base.astype(int) + 5, 0, 255).astype(np.uint8)
        arr[:, :, 3] = 255
        img = Image.fromarray(arr, "RGBA")
        dr = ImageDraw.Draw(img)
        dr.rectangle([0, 0, size - 1, size - 1], outline=(105, 108, 114, 255), width=2)
    elif kind == "dirt":
        arr = np.zeros((size, size, 4), dtype=np.uint8)
        noise = rng.integers(-16, 17, size=(size, size))
        arr[:, :, 0] = np.clip(138 + noise, 90, 185).astype(np.uint8)
        arr[:, :, 1] = np.clip(104 + noise, 70, 150).astype(np.uint8)
        arr[:, :, 2] = np.clip(72 + noise, 45, 115).astype(np.uint8)
        arr[:, :, 3] = 255
        img = Image.fromarray(arr, "RGBA")
    elif kind == "wall":
        dr.rectangle([0, 0, size - 1, size - 1], fill=(175, 180, 188, 255))
        for x in range(0, size, 32):
            dr.rectangle([x, 0, x + 15, 22], fill=(225, 60, 50, 255))
            dr.rectangle([x + 16, 0, x + 31, 22], fill=(242, 242, 242, 255))
        dr.line([0, 23, size, 23], fill=(95, 100, 110, 255), width=2)
    elif kind == "building":
        dr.rectangle([0, 0, size - 1, size - 1], fill=(64, 74, 92, 255))
        for y in range(10, size - 8, 20):
            for x in range(8, size - 8, 16):
                lit = rng.random() > 0.38
                col = (240, 224, 165, 255) if lit else (36, 44, 58, 255)
                dr.rectangle([x, y, x + 9, y + 12], fill=col)
    elif kind == "ramp":
        dr.rectangle([0, 0, size - 1, size - 1], fill=(82, 86, 94, 255))
        for y in range(0, size, 24):
            dr.polygon([(size // 2, y + 4), (size // 2 - 22, y + 18), (size // 2 - 12, y + 18),
                        (size // 2, y + 10), (size // 2 + 12, y + 18), (size // 2 + 22, y + 18)],
                       fill=(255, 205, 45, 255))
    else:
        dr.rectangle([0, 0, size - 1, size - 1], fill=(185, 190, 196, 255))
    return img


def bake_vertex_shade(n: np.ndarray, base_rgba=(255, 255, 255, 255)) -> tuple:
    """Simple directional sky+sun shading baked into vertex RGBA for crisp unlit WPK2 readability."""
    sun = np.array([0.45, 0.82, 0.35], dtype=np.float32)
    sun /= np.linalg.norm(sun)
    nd = float(np.dot(n, sun))
    lit = 0.56 + 0.44 * max(0.0, nd)
    lit = min(1.0, max(0.38, lit))
    return (
        int(base_rgba[0] * lit),
        int(base_rgba[1] * lit),
        int(base_rgba[2] * lit),
        int(base_rgba[3]),
    )


def write_wpk2(out_path: str, meshes: list, textures: dict, chunk_m: float = 200.0):
    """Write spatial-chunked WPK2 file.
    meshes: list of dicts {name, tex, flags, group, pos(Nx3 meters), uv(Nx2), rgba(Nx4), idx(Mx3)}
    textures: dict tex_name -> PIL.Image (RGBA)
    """
    chunk_du = chunk_m * DU_PER_M
    tex_names = sorted(textures.keys())
    tex_id = {n: i for i, n in enumerate(tex_names)}

    # Group triangles into spatial chunks by centroid XZ
    # key = (group, cx, cz) -> list of (tex_idx, flags, tri_verts_list)
    chunk_buckets = defaultdict(lambda: defaultdict(list))

    for m in meshes:
        pos = np.asarray(m["pos"], dtype=np.float32) * DU_PER_M
        uv = np.asarray(m["uv"], dtype=np.float32)
        rgba = np.asarray(m["rgba"], dtype=np.uint8)
        idx = np.asarray(m["idx"], dtype=np.int32).reshape(-1, 3)
        tidx = tex_id.get(m["tex"], 0xFFFF)
        flags = int(m.get("flags", 0))
        grp = int(m.get("group", 0))

        for tri in idx:
            p0, p1, p2 = pos[tri[0]], pos[tri[1]], pos[tri[2]]
            cx = int(math.floor(((p0[0] + p1[0] + p2[0]) / 3.0) / chunk_du))
            cz = int(math.floor(((p0[2] + p1[2] + p2[2]) / 3.0) / chunk_du))
            chunk_buckets[(grp, cx, cz)][(tidx, flags)].append((
                (p0, uv[tri[0]], rgba[tri[0]]),
                (p1, uv[tri[1]], rgba[tri[1]]),
                (p2, uv[tri[2]], rgba[tri[2]]),
            ))

    # Build binary blobs
    data_buf = bytearray()

    def put_blob(b: bytes) -> int:
        while len(data_buf) & 3:
            data_buf.append(0)
        off = len(data_buf)
        data_buf.extend(b)
        return off

    # 1. Textures (WPK_RGBA8 = fmt 16 for clean quality & zero banding)
    tex_records = []
    for n in tex_names:
        im = textures[n].convert("RGBA")
        # Ensure power-of-two <= 512 for GLES2 / Switch compatibility
        w, h = im.size
        nw = min(512, 1 << max(2, int(round(math.log2(max(4, w))))))
        nh = min(512, 1 << max(2, int(round(math.log2(max(4, h))))))
        if (nw, nh) != (w, h):
            # width, then height: Pillow picks the order itself by shape and version, and packs must come out the same everywhere
            im = im.convert("RGBa").resize((nw, im.height), Image.Resampling.LANCZOS)
            im = im.resize((nw, nh), Image.Resampling.LANCZOS).convert("RGBA")
        raw = im.tobytes()
        off = put_blob(raw)
        tex_records.append((n, nw, nh, 16, off, len(raw)))

    # 2. Chunks & Batches (max 60000 vertices per batch so u16 indices never overflow)
    chunks = []
    batches = []
    for (grp, cx, cz) in sorted(chunk_buckets.keys()):
        bdict = chunk_buckets[(grp, cx, cz)]
        first_batch = len(batches)
        clo = [1e30, 1e30, 1e30]
        chi = [-1e30, -1e30, -1e30]

        for (tidx, flags), tris in sorted(bdict.items(), key=lambda kv: (kv[0][1] & 3, kv[0][0])):
            v_chunks = [tris[i:i + 18000] for i in range(0, len(tris), 18000)]
            for sub in v_chunks:
                vbytes = bytearray()
                ibytes = bytearray()
                vi = 0
                for tri in sub:
                    for p, u, c in tri:
                        for k in range(3):
                            if p[k] < clo[k]:
                                clo[k] = float(p[k])
                            if p[k] > chi[k]:
                                chi[k] = float(p[k])
                        vbytes.extend(struct.pack("<3f2f4B",
                                                  float(p[0]), float(p[1]), float(p[2]),
                                                  float(u[0]), float(u[1]),
                                                  int(c[0]), int(c[1]), int(c[2]), int(c[3])))
                        ibytes.extend(struct.pack("<H", vi))
                        vi += 1
                voff = put_blob(bytes(vbytes))
                ioff = put_blob(bytes(ibytes))
                batches.append((tidx, flags, voff, vi, ioff, vi))

        n_batch = len(batches) - first_batch
        if n_batch > 0:
            chunks.append((clo, chi, first_batch, n_batch, grp))

    # Assemble WPK2 file
    header_sz = 32
    tex_off = header_sz
    chunk_off = tex_off + len(tex_records) * 64
    batch_off = chunk_off + len(chunks) * 36
    blob_base = batch_off + len(batches) * 20
    while blob_base & 3:
        blob_base += 1

    with open(out_path, "wb") as fp:
        fp.write(struct.pack("<4sIIIfIII", b"WPK2", len(tex_records), len(chunks), len(batches),
                             chunk_du, tex_off, chunk_off, batch_off))
        for n, w, h, fmt, off, sz in tex_records:
            fp.write(struct.pack("<48sHHIII", n.encode("latin1", "replace")[:47], w, h, fmt, blob_base + off, sz))
        for clo, chi, first_b, n_b, grp in chunks:
            fp.write(struct.pack("<6fIII", clo[0], clo[1], clo[2], chi[0], chi[1], chi[2], first_b, n_b, grp))
        for tidx, flags, voff, vcnt, ioff, icnt in batches:
            fp.write(struct.pack("<HHIIII", tidx, flags, blob_base + voff, vcnt, blob_base + ioff, icnt))
        pad = blob_base - fp.tell()
        if pad > 0:
            fp.write(b"\x00" * pad)
        fp.write(data_buf)


def build_wcl2(out_path: str, meshes: list, cell_m: float = 40.0):
    """Auto-classify triangles by face normal into WCL2 spatial-grid collision file.
    Returns (stats_dict, bounds_m[min_x, min_z, max_x, max_z], ground_tris_m).
    """
    tris = []  # (v9_du, kind_u32)
    ground_m = []
    min_x, min_z = 1e30, 1e30
    max_x, max_z = -1e30, -1e30
    n_ground = n_wall = n_skipped = 0

    for m in meshes:
        name = m.get("name", "")
        if should_skip_collision(name):
            n_skipped += len(m["idx"])
            continue
        pos = np.asarray(m["pos"], dtype=np.float32)  # meters
        idx = np.asarray(m["idx"], dtype=np.int32).reshape(-1, 3)
        surf = classify_surface(name)
        fwall = force_wall_collision(name)

        for t in idx:
            a, b, c = pos[t[0]], pos[t[1]], pos[t[2]]
            e1 = b - a
            e2 = c - a
            cr = np.cross(e1, e2)
            area2 = float(np.linalg.norm(cr))
            if area2 < 0.10:  # < 0.05 m^2 decorative micro-triangle
                n_skipped += 1
                continue
            n = cr / area2
            ny = float(n[1])
            if fwall:
                kind = COL_KIND_WALL
                n_wall += 1
            elif ny >= 0.65:
                kind = COL_KIND_GROUND | (surf << 8)
                n_ground += 1
                ground_m.append((a, b, c, surf))
            elif ny <= -0.65:
                # Downward-facing ceiling/underside: ignore so overpasses/tunnels stay clean
                n_skipped += 1
                continue
            else:
                kind = COL_KIND_WALL | (surf << 8)
                n_wall += 1

            v_du = np.concatenate([a, b, c]) * DU_PER_M
            tris.append((v_du, kind))
            for pt in (a, b, c):
                if pt[0] < min_x: min_x = float(pt[0])
                if pt[0] > max_x: max_x = float(pt[0])
                if pt[2] < min_z: min_z = float(pt[2])
                if pt[2] > max_z: max_z = float(pt[2])

    if not tris:
        raise RuntimeError("No valid collision triangles found!")

    cell_du = cell_m * DU_PER_M
    x0 = (min_x - cell_m) * DU_PER_M
    z0 = (min_z - cell_m) * DU_PER_M
    gw = max(1, int(math.ceil(((max_x - min_x) + 2 * cell_m) / cell_m)))
    gh = max(1, int(math.ceil(((max_z - min_z) + 2 * cell_m) / cell_m)))

    grid = [[] for _ in range(gw * gh)]
    for ti, (v, _) in enumerate(tris):
        tx0 = min(v[0], v[3], v[6])
        tx1 = max(v[0], v[3], v[6])
        tz0 = min(v[2], v[5], v[8])
        tz1 = max(v[2], v[5], v[8])
        cx0 = max(0, min(gw - 1, int(math.floor((tx0 - x0) / cell_du))))
        cx1 = max(0, min(gw - 1, int(math.floor((tx1 - x0) / cell_du))))
        cz0 = max(0, min(gh - 1, int(math.floor((tz0 - z0) / cell_du))))
        cz1 = max(0, min(gh - 1, int(math.floor((tz1 - z0) / cell_du))))
        for cz in range(cz0, cz1 + 1):
            row = cz * gw
            for cx in range(cx0, cx1 + 1):
                grid[row + cx].append(ti)

    cell_hdr = bytearray()
    tri_list = bytearray()
    cursor = 0
    for bucket in grid:
        cell_hdr.extend(struct.pack("<II", cursor, len(bucket)))
        for ti in bucket:
            tri_list.extend(struct.pack("<I", ti))
        cursor += len(bucket)

    tri_buf = bytearray()
    for v, kind in tris:
        tri_buf.extend(struct.pack("<9fI", *[float(x) for x in v], int(kind)))

    hdr_sz = 40
    cell_off = hdr_sz
    tri_off = cell_off + len(cell_hdr)
    list_off = tri_off + len(tri_buf)
    with open(out_path, "wb") as fp:
        fp.write(struct.pack("<4sI3f5I", b"WCL2", len(tris), cell_du, x0, z0,
                             gw, gh, cell_off, tri_off, list_off))
        fp.write(cell_hdr)
        fp.write(tri_buf)
        fp.write(tri_list)

    stats = {"ground": n_ground, "wall": n_wall, "skipped": n_skipped, "grid": f"{gw}x{gh}"}
    return stats, [min_x, min_z, max_x, max_z], ground_m


def render_minimap(out_path: str, ground_m: list, bounds_m: list, size: int = 512):
    """Render an orthographic top-down minimap PNG from drivable ground triangles.
    As seen from above: +x to the right, image row 0 = min z (yaw 0 = +z points down)."""
    img = Image.new("RGBA", (size, size), (14, 18, 26, 210))
    dr = ImageDraw.Draw(img)
    min_x, min_z, max_x, max_z = bounds_m
    span = max(10.0, max(max_x - min_x, max_z - min_z))
    cx = 0.5 * (min_x + max_x)
    cz = 0.5 * (min_z + max_z)
    pad = 0.90 * size / span

    def to_px(pt):
        return (int(size * 0.5 + (pt[0] - cx) * pad), int(size * 0.5 + (pt[2] - cz) * pad))

    surf_colors = {
        COL_SURF_ASPHALT: (195, 202, 214, 255),
        COL_SURF_DIRT:    (178, 138, 92, 255),
        COL_SURF_GRASS:   (88, 148, 86, 255),
        COL_SURF_CURB:    (235, 110, 90, 255),
        COL_SURF_WATER:   (55, 118, 185, 255),
    }
    for a, b, c, surf in ground_m:
        col = surf_colors.get(surf, (195, 202, 214, 255))
        dr.polygon([to_px(a), to_px(b), to_px(c)], fill=col)

    img.save(out_path)


MTL_OPTS = {"-blendu": 1, "-blendv": 1, "-boost": 1, "-mm": 2, "-o": 3, "-s": 3, "-t": 3, "-texres": 1, "-clamp": 1, "-bm": 1, "-imfchan": 1, "-type": 1}


def mtl_file(s: str) -> str:
    """The file of a map_Kd line: its options (-s 2 2 2 ...) left out; a file name may have spaces."""
    p = s.split()
    i = 0
    while i < len(p) and p[i] in MTL_OPTS:
        opt, i, left = p[i], i + 1, 0
        while left < MTL_OPTS[opt] and i < len(p) - 1:
            if opt in ("-mm", "-o", "-s", "-t"):  # (-o, -s and -t may have fewer numbers)
                try:
                    float(p[i])
                except ValueError:
                    break
            i, left = i + 1, left + 1
    return " ".join(p[i:]).replace("\\", "/")


# ---- Simple .OBJ loader (supports mtllib, usemtl, multi-object groups) ----
def load_obj(obj_path: str):
    base_dir = os.path.dirname(os.path.abspath(obj_path))
    verts, uvs, norms = [], [], []
    mtl_tex = {}
    known = set()
    cur_obj = "default"
    cur_mtl = "default"
    groups = defaultdict(list)

    with open(obj_path, "r", encoding="utf-8", errors="replace") as f:
        for line in f:
            line = line.strip()
            if not line or line.startswith("#"):
                continue
            parts = line.split()
            cmd = parts[0]
            if cmd == "mtllib" and len(parts) >= 2:
                mpath = os.path.join(base_dir, " ".join(parts[1:]))
                if not os.path.isfile(mpath):
                    print(f"warning: material file not found: {mpath}", file=sys.stderr)
                else:
                    mname = None
                    with open(mpath, "r", encoding="utf-8", errors="replace") as mf:
                        for ml in mf:
                            ml = ml.strip()
                            if ml.startswith("newmtl "):
                                mname = ml[7:].strip()
                                known.add(mname)
                            elif ml.startswith("map_Kd ") and mname:
                                mtl_tex[mname] = mtl_file(ml[7:])
            elif cmd in ("o", "g") and len(parts) >= 2:
                cur_obj = " ".join(parts[1:])
            elif cmd == "usemtl" and len(parts) >= 2:
                cur_mtl = line[7:].strip()
            elif cmd == "v" and len(parts) >= 4:
                verts.append((float(parts[1]), float(parts[2]), float(parts[3])))
            elif cmd == "vt" and len(parts) >= 3:
                uvs.append((float(parts[1]), 1.0 - float(parts[2])))
            elif cmd == "vn" and len(parts) >= 4:
                norms.append((float(parts[1]), float(parts[2]), float(parts[3])))
            elif cmd == "f" and len(parts) >= 4:
                poly = []
                for tok in parts[1:]:
                    sp = tok.split("/")
                    vi = int(sp[0]) - 1 if int(sp[0]) > 0 else len(verts) + int(sp[0])
                    ti = -1
                    if len(sp) > 1 and sp[1]:
                        ti = int(sp[1]) - 1 if int(sp[1]) > 0 else len(uvs) + int(sp[1])
                    ni = int(sp[2]) - 1 if len(sp) > 2 and sp[2] else -1
                    poly.append((vi, ti, ni))
                for k in range(1, len(poly) - 1):
                    groups[(cur_obj, cur_mtl)].append((poly[0], poly[k], poly[k + 1]))

    textures = {"default": make_procedural_tex("default", 64)}
    meshes = []
    missing = set()
    for (oname, mname), tris in groups.items():
        tkey = "default"
        if mname in mtl_tex:
            tfile = os.path.join(base_dir, mtl_tex[mname])
            if os.path.isfile(tfile):
                tkey = mname
                if tkey not in textures:
                    textures[tkey] = Image.open(tfile).convert("RGBA")
            else:
                missing.add(f"texture not found for material '{mname}': {tfile}")
        elif mname != "default" and mname not in known:
            missing.add(f"material '{mname}' is not in the .mtl file")
        pos_l, uv_l, col_l, idx_l = [], [], [], []
        for tri in tris:
            p0 = np.array(verts[tri[0][0]], dtype=np.float32)
            p1 = np.array(verts[tri[1][0]], dtype=np.float32)
            p2 = np.array(verts[tri[2][0]], dtype=np.float32)
            cr = np.cross(p1 - p0, p2 - p0)
            nl = float(np.linalg.norm(cr))
            fn = cr / nl if nl > 1e-6 else np.array([0, 1, 0], dtype=np.float32)
            sh = bake_vertex_shade(fn)
            base_i = len(pos_l)
            for vi, ti, _ in tri:
                pos_l.append(verts[vi])
                uv_l.append(uvs[ti] if 0 <= ti < len(uvs) else (0.0, 0.0))
                col_l.append(sh)
            idx_l.append((base_i, base_i + 1, base_i + 2))
        meshes.append({
            "name": f"{oname}_{mname}",
            "tex": tkey,
            "flags": 0,
            "group": 0,
            "pos": pos_l,
            "uv": uv_l,
            "rgba": col_l,
            "idx": idx_l,
        })
    for m in sorted(missing):
        print(f"warning: {m} (the default texture is used)", file=sys.stderr)
    return meshes, textures


# ---- Minimal binary glTF (.glb) loader ----
def glb_mesh_placements(gltf: dict) -> list:
    """(mesh index, 4x4 world matrix) for every node with a mesh: an object's move / turn / scale is on its node."""
    nodes = gltf.get("nodes", [])

    def local(n):
        if "matrix" in n:
            return np.array(n["matrix"], dtype=np.float64).reshape(4, 4).T  # glTF is column-major
        x, y, z, w = n.get("rotation", (0, 0, 0, 1))
        m = np.eye(4)
        m[:3, :3] = np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
                              [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                              [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]]) * np.array(n.get("scale", (1, 1, 1)))
        m[:3, 3] = n.get("translation", (0, 0, 0))
        return m

    placed = []

    def walk(i, parent):
        world = parent @ local(nodes[i])
        if "mesh" in nodes[i]:
            placed.append((nodes[i]["mesh"], world))
        for c in nodes[i].get("children", []):
            walk(c, world)

    children = {c for n in nodes for c in n.get("children", [])}
    for i in range(len(nodes)):
        if i not in children:
            walk(i, np.eye(4))
    # a file without nodes: the meshes as they are
    return placed or [(i, np.eye(4)) for i in range(len(gltf.get("meshes", [])))]


def load_glb(glb_path: str):
    with open(glb_path, "rb") as f:
        data = f.read()
    magic, ver, total = struct.unpack_from("<4sII", data, 0)
    if magic != b"glTF":
        raise RuntimeError("Not a valid .glb file")
    off = 12
    gltf = None
    bin_blob = b""
    while off + 8 <= len(data):
        clen, ctype = struct.unpack_from("<II", data, off)
        chunk = data[off + 8:off + 8 + clen]
        off += 8 + clen
        if ctype == 0x4E4F534A:
            gltf = json.loads(chunk.decode("utf-8"))
        elif ctype == 0x004E4942:
            bin_blob = chunk

    def read_accessor(ai):
        acc = gltf["accessors"][ai]
        bv = gltf["bufferViews"][acc["bufferView"]]
        boff = bv.get("byteOffset", 0) + acc.get("byteOffset", 0)
        cnt = acc["count"]
        ctype = acc["componentType"]
        dtype = {5120: np.int8, 5121: np.uint8, 5122: np.int16, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}[ctype]
        comps = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}[acc["type"]]
        stride = bv.get("byteStride", np.dtype(dtype).itemsize * comps)
        arr = np.empty((cnt, comps), dtype=dtype)
        elem_sz = np.dtype(dtype).itemsize * comps
        for i in range(cnt):
            arr[i] = np.frombuffer(bin_blob, dtype=dtype, count=comps, offset=boff + i * stride)
        return arr

    textures = {"default": make_procedural_tex("default", 64)}
    mat_tex = {}
    for mi, mat in enumerate(gltf.get("materials", [])):
        pbr = mat.get("pbrMetallicRoughness", {})
        bct = pbr.get("baseColorTexture")
        if bct is not None:
            ti = gltf["textures"][bct["index"]]["source"]
            img_info = gltf["images"][ti]
            if "bufferView" in img_info:
                bv = gltf["bufferViews"][img_info["bufferView"]]
                raw = bin_blob[bv.get("byteOffset", 0):bv.get("byteOffset", 0) + bv["byteLength"]]
                tkey = f"mat_{mi}"
                textures[tkey] = Image.open(io.BytesIO(raw)).convert("RGBA")
                mat_tex[mi] = tkey

    meshes = []
    for mi_, world in glb_mesh_placements(gltf):
        mesh = gltf["meshes"][mi_]
        mname = mesh.get("name", "mesh")
        for pi, prim in enumerate(mesh.get("primitives", [])):
            attrs = prim["attributes"]
            pos = read_accessor(attrs["POSITION"]).astype(np.float32)
            uv = read_accessor(attrs["TEXCOORD_0"]).astype(np.float32) if "TEXCOORD_0" in attrs else np.zeros((len(pos), 2), np.float32)
            if "indices" in prim:
                idx = read_accessor(prim["indices"]).reshape(-1, 3).astype(np.int32)
            else:
                idx = np.arange(len(pos), dtype=np.int32).reshape(-1, 3)
            pos = (pos @ world[:3, :3].T + world[:3, 3]).astype(np.float32)
            if np.linalg.det(world[:3, :3]) < 0:  # a mirrored object: keep the faces' front outwards
                idx = idx[:, ::-1].copy()
            rgba = np.full((len(pos), 4), 230, dtype=np.uint8)
            rgba[:, 3] = 255
            mi = prim.get("material", -1)
            meshes.append({
                "name": f"{mname}_{pi}",
                "tex": mat_tex.get(mi, "default"),
                "flags": 0,
                "group": 0,
                "pos": pos,
                "uv": uv,
                "rgba": rgba,
                "idx": idx,
            })
    return meshes, textures


# ---- Built-in Sample Open-World Sandbox Generator ----
def add_quad(pos, uv, rgba, idx, p0, p1, p2, p3, uv_scale=(1.0, 1.0), base_col=(255, 255, 255, 255)):
    p0, p1, p2, p3 = [np.array(p, dtype=np.float32) for p in (p0, p1, p2, p3)]
    n = np.cross(p1 - p0, p2 - p0)
    nl = float(np.linalg.norm(n))
    n = n / nl if nl > 1e-6 else np.array([0, 1, 0], dtype=np.float32)
    sh = bake_vertex_shade(n, base_col)
    b = len(pos)
    pos.extend([p0, p1, p2, p3])
    uv.extend([(0, 0), (uv_scale[0], 0), (uv_scale[0], uv_scale[1]), (0, uv_scale[1])])
    rgba.extend([sh, sh, sh, sh])
    idx.extend([(b, b + 1, b + 2), (b, b + 2, b + 3)])


def add_box(pos, uv, rgba, idx, cx, y0, cz, sx, sy, sz, uv_scale=1.0, col=(255, 255, 255, 255)):
    hx, hz = sx * 0.5, sz * 0.5
    y1 = y0 + sy
    # Top
    add_quad(pos, uv, rgba, idx, (cx - hx, y1, cz - hz), (cx + hx, y1, cz - hz), (cx + hx, y1, cz + hz), (cx - hx, y1, cz + hz), (sx / 10.0 * uv_scale, sz / 10.0 * uv_scale), col)
    # Front (+z)
    add_quad(pos, uv, rgba, idx, (cx - hx, y0, cz + hz), (cx + hx, y0, cz + hz), (cx + hx, y1, cz + hz), (cx - hx, y1, cz + hz), (sx / 10.0 * uv_scale, sy / 10.0 * uv_scale), col)
    # Back (-z)
    add_quad(pos, uv, rgba, idx, (cx + hx, y0, cz - hz), (cx - hx, y0, cz - hz), (cx - hx, y1, cz - hz), (cx + hx, y1, cz - hz), (sx / 10.0 * uv_scale, sy / 10.0 * uv_scale), col)
    # Right (+x)
    add_quad(pos, uv, rgba, idx, (cx + hx, y0, cz + hz), (cx + hx, y0, cz - hz), (cx + hx, y1, cz - hz), (cx + hx, y1, cz + hz), (sz / 10.0 * uv_scale, sy / 10.0 * uv_scale), col)
    # Left (-x)
    add_quad(pos, uv, rgba, idx, (cx - hx, y0, cz - hz), (cx - hx, y0, cz + hz), (cx - hx, y1, cz + hz), (cx - hx, y1, cz - hz), (sz / 10.0 * uv_scale, sy / 10.0 * uv_scale), col)


def add_block(pos, uv, rgba, idx, x0, x1, z0, z1, y0, y1, col=(255, 255, 255, 255)):
    """A solid block x0..x1, z0..z1, y0..y1 whose top faces up (drivable ground) and whose four sides are walls
    (add_box's top faces down, so the packer drops it as a ceiling)."""
    add_quad(pos, uv, rgba, idx, (x0, y1, z1), (x1, y1, z1), (x1, y1, z0), (x0, y1, z0), ((x1 - x0) / 4.0, (z1 - z0) / 4.0), col)
    add_quad(pos, uv, rgba, idx, (x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1), ((x1 - x0) / 4.0, 1.0), col)  # +z
    add_quad(pos, uv, rgba, idx, (x1, y0, z0), (x0, y0, z0), (x0, y1, z0), (x1, y1, z0), ((x1 - x0) / 4.0, 1.0), col)  # -z
    add_quad(pos, uv, rgba, idx, (x1, y0, z1), (x1, y0, z0), (x1, y1, z0), (x1, y1, z1), ((z1 - z0) / 4.0, 1.0), col)  # +x
    add_quad(pos, uv, rgba, idx, (x0, y0, z0), (x0, y0, z1), (x0, y1, z1), (x0, y1, z0), ((z1 - z0) / 4.0, 1.0), col)  # -x


def generate_sample_sandbox():
    """Generate a rich open-world sandbox map (600m x 600m):
    - Central drift plaza (asphalt)
    - Wide perimeter highway ring + straightaway
    - Multi-level overpass bridge (tests driving both under and over!)
    - Jump ramp
    - Dirt off-road hillside (tests surface grip + pitch/roll)
    - Stylized city buildings & perimeter guardrails (tests wall slide + sparks)
    """
    textures = {
        "asphalt": make_procedural_tex("asphalt", 128),
        "plaza": make_procedural_tex("plaza", 128),
        "dirt": make_procedural_tex("dirt", 128),
        "wall": make_procedural_tex("wall", 128),
        "building": make_procedural_tex("building", 128),
        "ramp": make_procedural_tex("ramp", 128),
    }

    # 1. Main Plaza Floor (600m x 600m tiled)
    p_pos, p_uv, p_col, p_idx = [], [], [], []
    step = 60.0
    for ix in range(-5, 5):
        for iz in range(-5, 5):
            x0, x1 = ix * step, (ix + 1) * step
            z0, z1 = iz * step, (iz + 1) * step
            add_quad(p_pos, p_uv, p_col, p_idx, (x0, 0, z1), (x1, 0, z1), (x1, 0, z0), (x0, 0, z0), (4.0, 4.0))

    # 2. Highway Loop + Overpass Deck (elevated y = 8m across center, with gentle on/off ramps)
    r_pos, r_uv, r_col, r_idx = [], [], [], []
    # North-South straightaway ribbon at y=0.05
    for iz in range(-14, 14):
        z0, z1 = iz * 20.0, (iz + 1) * 20.0
        add_quad(r_pos, r_uv, r_col, r_idx, (-12, 0.06, z1), (12, 0.06, z1), (12, 0.06, z0), (-12, 0.06, z0), (1.0, 1.0))
    # East-West elevated overpass at z = 60, x from -160 to +160 (ramps -160..-80, deck -80..+80 at y=8m, ramp +80..+160)
    ov_z0, ov_z1 = 50.0, 70.0
    def ov_y(x):
        ax = abs(x)
        if ax <= 70.0:
            return 8.0
        if ax >= 150.0:
            return 0.05
        t = (150.0 - ax) / 80.0
        return 0.05 + 7.95 * (t * t * (3.0 - 2.0 * t))
    for i in range(32):
        x0 = -160.0 + i * 10.0
        x1 = x0 + 10.0
        y0, y1 = ov_y(x0), ov_y(x1)
        add_quad(r_pos, r_uv, r_col, r_idx, (x0, y0, ov_z1), (x1, y1, ov_z1), (x1, y1, ov_z0), (x0, y0, ov_z0), (1.0, 1.0))

    # 3. Jump Ramp in SE quadrant (x=65..85, z=-60..-15 rises to 4.5m, back slope -15..+5)
    # Winding order ensures +Y upward face normal so WCL2 auto-classifies it as drivable ground!
    jm_pos, jm_uv, jm_col, jm_idx = [], [], [], []
    add_quad(jm_pos, jm_uv, jm_col, jm_idx, (65, 4.5, -15), (85, 4.5, -15), (85, 0.05, -60), (65, 0.05, -60), (1.0, 2.0))
    add_quad(jm_pos, jm_uv, jm_col, jm_idx, (65, 0.05, 5), (85, 0.05, 5), (85, 4.5, -15), (65, 4.5, -15), (1.0, 1.0))

    # 4. Dirt Off-Road Hill in SW quadrant (x=-220..-60, z=-220..-60)
    d_pos, d_uv, d_col, d_idx = [], [], [], []
    def hill_y(x, z):
        dx = (x + 140.0) / 65.0
        dz = (z + 140.0) / 65.0
        r2 = dx * dx + dz * dz
        if r2 >= 1.0:
            return 0.04
        return 0.04 + 9.5 * (1.0 - r2) * (1.0 - r2)
    for ix in range(16):
        for iz in range(16):
            x0, x1 = -220.0 + ix * 10.0, -210.0 + ix * 10.0
            z0, z1 = -220.0 + iz * 10.0, -210.0 + iz * 10.0
            add_quad(d_pos, d_uv, d_col, d_idx,
                     (x0, hill_y(x0, z1), z1), (x1, hill_y(x1, z1), z1),
                     (x1, hill_y(x1, z0), z0), (x0, hill_y(x0, z0), z0), (1.0, 1.0))

    # 5. Perimeter Guardrails (at +/- 295m, 2.5m tall)
    w_pos, w_uv, w_col, w_idx = [], [], [], []
    add_box(w_pos, w_uv, w_col, w_idx, 0, 0,  295, 592, 2.6, 2.5, 0.4)
    add_box(w_pos, w_uv, w_col, w_idx, 0, 0, -295, 592, 2.6, 2.5, 0.4)
    add_box(w_pos, w_uv, w_col, w_idx,  295, 0, 0, 2.5, 2.6, 592, 0.4)
    add_box(w_pos, w_uv, w_col, w_idx, -295, 0, 0, 2.5, 2.6, 592, 0.4)

    # 6. Stylized Skyline Buildings + Overpass Pillars
    b_pos, b_uv, b_col, b_idx = [], [], [], []
    buildings = [
        (160, 180, 42, 65, 42), (-170, 175, 48, 82, 38), (195, -165, 52, 54, 48),
        (140, 130, 28, 38, 28), (-145, 135, 32, 46, 32), (210, 15, 36, 72, 44),
        (-215, 10, 38, 60, 40), (45, 195, 30, 50, 30), (-55, 195, 34, 68, 34),
    ]
    for bx, bz, sx, sy, sz in buildings:
        add_box(b_pos, b_uv, b_col, b_idx, bx, 0, bz, sx, sy, sz, 0.6)
    # Overpass support pillars (clear of central road x=-12..12)
    for px in (-60, -24, 24, 60):
        add_box(b_pos, b_uv, b_col, b_idx, px, 0, 52, 2.4, 8.0, 2.4, 0.5)
        add_box(b_pos, b_uv, b_col, b_idx, px, 0, 68, 2.4, 8.0, 2.4, 0.5)

    # 7. Kerbs & stairs test strip (x=25..55, heading +z from z=-235): a 15 cm kerb, a 25 cm median, eight 18 cm steps up
    #    to a 1.44 m platform and eight down again; beside it (x=14..22) a 60 cm ledge, which is a wall (taller than a step)
    k_pos, k_uv, k_col, k_idx = [], [], [], []
    add_block(k_pos, k_uv, k_col, k_idx, 25.0, 55.0, -215.4, -215.0, 0.0, 0.15)    # kerb
    add_block(k_pos, k_uv, k_col, k_idx, 25.0, 55.0, -206.0, -205.0, 0.0, 0.25)    # median
    rise, tread, z = 0.18, 0.7, -195.0
    for i in range(8):                                                             # up
        add_block(k_pos, k_uv, k_col, k_idx, 30.0, 50.0, z + i * tread, z + (i + 1) * tread, 0.0, rise * (i + 1))
    top_z0, top_z1 = z + 8 * tread, z + 8 * tread + 12.0
    add_block(k_pos, k_uv, k_col, k_idx, 30.0, 50.0, top_z0, top_z1, 0.0, rise * 8)  # platform
    for i in range(8):                                                             # down
        add_block(k_pos, k_uv, k_col, k_idx, 30.0, 50.0, top_z1 + i * tread, top_z1 + (i + 1) * tread, 0.0, rise * (7 - i))
    l_pos, l_uv, l_col, l_idx = [], [], [], []
    add_block(l_pos, l_uv, l_col, l_idx, 14.0, 22.0, -200.0, -190.0, 0.0, 0.6)     # 60 cm ledge

    meshes = [
        {"name": "ROAD_plaza",    "tex": "plaza",    "flags": 0, "group": 0, "pos": p_pos,  "uv": p_uv,  "rgba": p_col,  "idx": p_idx},
        {"name": "ROAD_highway",  "tex": "asphalt",  "flags": 0, "group": 0, "pos": r_pos,  "uv": r_uv,  "rgba": r_col,  "idx": r_idx},
        {"name": "ROAD_ramp",     "tex": "ramp",     "flags": 0, "group": 0, "pos": jm_pos, "uv": jm_uv, "rgba": jm_col, "idx": jm_idx},
        {"name": "DIRT_hill",     "tex": "dirt",     "flags": 0, "group": 0, "pos": d_pos,  "uv": d_uv,  "rgba": d_col,  "idx": d_idx},
        {"name": "WALL_barriers", "tex": "wall",     "flags": 0, "group": 1, "pos": w_pos,  "uv": w_uv,  "rgba": w_col,  "idx": w_idx},
        {"name": "WALL_city",     "tex": "building", "flags": 0, "group": 2, "pos": b_pos,  "uv": b_uv,  "rgba": b_col,  "idx": b_idx},
        {"name": "KERB_steps",    "tex": "plaza",    "flags": 0, "group": 0, "pos": k_pos,  "uv": k_uv,  "rgba": k_col,  "idx": k_idx},
        {"name": "LEDGE_block",   "tex": "ramp",     "flags": 0, "group": 0, "pos": l_pos,  "uv": l_uv,  "rgba": l_col,  "idx": l_idx},
    ]
    spawns = [
        {"name": "Highway Straight", "pos": [0.0, 0.2, -120.0], "yaw": 0.0},
        {"name": "Overpass Deck",    "pos": [-50.0, 8.2, 60.0], "yaw": 90.0},
        {"name": "Jump Ramp Approach", "pos": [75.0, 0.2, -135.0], "yaw": 0.0},
        {"name": "Dirt Hill Summit", "pos": [-140.0, 10.0, -140.0], "yaw": 45.0},
        {"name": "Kerbs & Stairs",   "pos": [40.0, 0.2, -235.0], "yaw": 0.0},
        {"name": "Ledge (60 cm wall)", "pos": [18.0, 0.2, -235.0], "yaw": 0.0},
    ]
    return meshes, textures, spawns


def main():
    ap = argparse.ArgumentParser(description="Pack .glb/.obj 3D map (or sample sandbox) into a Fura3DXPlus .F3DLC archive.")
    ap.add_argument("input", nargs="?", help="Input .glb or .obj file (omit when using --make-sample)")
    ap.add_argument("output", help="Output .F3DLC file path")
    ap.add_argument("--make-sample", action="store_true", help="Generate the built-in Fura Open Sandbox sample map")
    ap.add_argument("--id", default="", help="Pack ID (alphanumeric/underscore)")
    ap.add_argument("--name", default="", help="Display name")
    ap.add_argument("--author", default="FuraHan", help="Author name")
    ap.add_argument("--desc", default="Custom open-world free roam map.", help="Short description")
    ap.add_argument("--chunk", type=float, default=200.0, help="WPK spatial chunk size in meters (default 200)")
    ap.add_argument("--cell", type=float, default=40.0, help="WCL collision grid cell size in meters (default 40)")
    ap.add_argument("--kill-y", type=float, default=-20.0, help="Void rescue altitude in meters (default -20)")
    ap.add_argument("--spawns", default="", help="Optional JSON file containing spawns[] array")
    args = ap.parse_args()

    if args.make_sample:
        pack_id = args.id or "fura_sandbox"
        name = args.name or "Fura Open Sandbox"
        desc = "Open-world test arena: highway straight, multi-level overpass, jump ramp, dirt hill, kerbs and stairs."
        meshes, textures, spawns = generate_sample_sandbox()
    else:
        if not args.input or not os.path.isfile(args.input):
            raise SystemExit("Error: specify an input .glb/.obj file or pass --make-sample")
        stem = os.path.splitext(os.path.basename(args.input))[0]
        pack_id = args.id or "".join(c if c.isalnum() or c in "_-" else "_" for c in stem.lower())
        name = args.name or stem.replace("_", " ").title()
        desc = args.desc
        ext = os.path.splitext(args.input)[1].lower()
        if ext == ".obj":
            meshes, textures = load_obj(args.input)
        elif ext == ".glb":
            meshes, textures = load_glb(args.input)
        else:
            raise SystemExit(f"Unsupported format {ext} (supported: .glb, .obj)")
        spawns = [{"name": "Default Start", "pos": [0.0, 2.0, 0.0], "yaw": 0.0}]
        if args.spawns and os.path.isfile(args.spawns):
            spawns = json.load(open(args.spawns, "r", encoding="utf-8"))

    work_dir = os.path.dirname(os.path.abspath(args.output))
    os.makedirs(work_dir, exist_ok=True)
    tmp_wpk = args.output + ".map.wpk"
    tmp_wcl = args.output + ".map.wcl"
    tmp_mm  = args.output + ".minimap.png"

    print(f"[pack_custom_map] Packing WPK2 ({len(meshes)} meshes, {len(textures)} textures)...")
    write_wpk2(tmp_wpk, meshes, textures, chunk_m=args.chunk)

    print(f"[pack_custom_map] Building auto-classified WCL2 collision (cell={args.cell}m)...")
    stats, bounds_m, ground_m = build_wcl2(tmp_wcl, meshes, cell_m=args.cell)
    print(f"  -> WCL2: {stats['ground']} ground tris, {stats['wall']} wall tris, {stats['skipped']} skipped, grid {stats['grid']}")

    print(f"[pack_custom_map] Rendering 512x512 orthographic minimap...")
    render_minimap(tmp_mm, ground_m, bounds_m, size=512)

    manifest = {
        "id": pack_id,
        "name": name,
        "author": args.author,
        "version": "1.0.0",
        "type": "map",
        "description": desc,
        "capabilities": ["freeroam"],
        "wpk_day": "map.wpk",
        "wcl": "map.wcl",
        "minimap": "minimap.png",
        "minimap_bounds": [round(x, 2) for x in bounds_m],
        "kill_y": args.kill_y,
        "spawns": spawns,
        "routes": [],
    }

    with zipfile.ZipFile(args.output, "w", compression=zipfile.ZIP_DEFLATED) as zf:
        zf.writestr(f"{pack_id}/manifest.json", json.dumps(manifest, indent=2))
        zf.write(tmp_wpk, f"{pack_id}/map.wpk")
        zf.write(tmp_wcl, f"{pack_id}/map.wcl")
        zf.write(tmp_mm,  f"{pack_id}/minimap.png")

    for p in (tmp_wpk, tmp_wcl, tmp_mm):
        if os.path.exists(p):
            os.remove(p)

    sz_kb = os.path.getsize(args.output) / 1024.0
    print(f"[pack_custom_map] Wrote {args.output} ({sz_kb:.1f} KB)")


if __name__ == "__main__":
    main()
