#!/usr/bin/env python3
"""The converted data folder made into a console's: consoledata.py ps3|psp [--check] [--only REGEX]

  ps3  big-endian, the textures full size as DXT (from output/data)
  psp  little-endian as it is, the textures at most 256 a side as DXT, no reflections (their cubes and normals), the songs as MP3 too

Reads output/data (ps3: menu.bin and meters.bin from output/mini/data: the same pictures, zlib-packed; psp: all of it from
output/mini/data, so no buildings and no night maps: the day's under the night sky), writes <console>/data.
Only files whose source or this script changed are redone. --check reads the result back and compares it with the source."""
import argparse, ctypes, os, re, struct, subprocess, sys, zlib
from concurrent.futures import ProcessPoolExecutor
import numpy as np

E = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
R = os.path.dirname(E)
sys.path.insert(0, os.path.join(R, "tools"))
from mini import drop_buildings, menu_sprites, unwpz  # noqa: E402

BITS = ((5, 6, 5, 0), (4, 4, 4, 4), (5, 5, 5, 1))
BC = None
CONSOLE = sys.argv[1] if len(sys.argv) > 1 else "ps3"
SKIP = re.compile(r"(build-info\.json$|rtmovie/|.*\.(mp4|wmv|m4a)$%s)" % ("|stagefx/|minicourse|aura" if CONSOLE == "psp" else ""))  # (psp: scenery and a menu's 3D map the game does without, 10 MB)


def bc():
    global BC
    if not BC: BC = ctypes.CDLL(os.path.join(E, "common", "bc.so"))
    return BC


def rgba(px, w, h, fmt):
    if fmt == 16: return np.frombuffer(px, np.uint8, w * h * 4).reshape(h, w, 4)
    a, out, shift = np.frombuffer(px, "<u2", w * h).reshape(h, w).astype(np.uint32), np.full((h, w, 4), 255, np.uint8), 16
    for c, b in enumerate(BITS[fmt]):
        if b: shift -= b; out[..., c] = ((a >> shift) & ((1 << b) - 1)) * 255 // ((1 << b) - 1)
    return out


def dxt(px, w, h, fmt):
    """(the wpk format: 9 DXT1, 10 DXT1 with holes, 12 DXT5; all its levels)"""
    a = rgba(px, w, h, fmt)
    al = a[..., 3]
    kind = 0 if al.min() == 255 else 1 if fmt == 2 else 2
    out = b""
    while True:
        h, w = a.shape[:2]
        a = np.ascontiguousarray(a)
        buf = ctypes.create_string_buffer(((w + 3) // 4) * ((h + 3) // 4) * (16 if kind == 2 else 8))
        bc().bc_encode(a.ctypes.data_as(ctypes.c_void_p), w, h, kind, buf)
        out += buf.raw
        if w == 1 and h == 1: return (9, 10, 12)[kind], out
        b = a.astype(np.uint32)
        if h > 1: b = b[0::2] + b[1::2]
        else: b = b * 2
        b = b[:, 0::2] + b[:, 1::2] if w > 1 else b * 2
        a = ((b + 2) // 4).astype(np.uint8)


def undxt(d, w, h, fmt):
    out = np.zeros((h, w, 4), np.uint8)
    bc().bc_decode(d, w, h, {9: 0, 10: 1, 12: 2}[fmt], out.ctypes.data_as(ctypes.c_void_p))
    return out


def swap(b, kind):
    """little-endian vertices or words as big-endian (and back)"""
    if kind == "2": return np.frombuffer(b, "<u2").astype(">u2").tobytes()
    if kind == "4": return np.frombuffer(b, "<u4").astype(">u4").tobytes()
    if kind in ("v24", "v32"):  # 5 floats, 4 bytes, (4 shorts)
        n = int(kind[1:])
        a = np.frombuffer(b, np.uint8).reshape(-1, n).copy()
        a[:, :20] = a[:, :20].reshape(-1, 5, 4)[:, :, ::-1].reshape(-1, 20)
        if n == 32: a[:, 24:] = a[:, 24:].reshape(-1, 4, 2)[:, :, ::-1].reshape(-1, 8)
        return a.tobytes()
    return b


class Wpk:
    """a pack: tables of tuples, and the pieces they point at by offset"""
    def __init__(s, d, e="<"):
        s.magic, nt, nc, nb, s.size, to, co, bo = struct.unpack_from(e + "4sIIIfIII", d)
        v3 = s.magic == b"WPK3"
        s.stride, brec = (32, "HHIIIIBBHHH") if v3 else (24, "HHIIII")
        crec = 32 if s.magic == b"WPK1" else 36
        g = lambda f, at, n: [struct.unpack_from(e + f, d, at + i * struct.calcsize(e + f)) for i in range(n)]
        s.tex, s.chunk, s.batch = g("48sHHIII", to, nt), g("6f%dI" % (crec // 4 - 6), co, nc), g(brec, bo, nb)
        s.cubes, s.gloss = [], []
        if not v3 and d[-4:] == b"GLS1":
            off = struct.unpack_from(e + "I", d, len(d) - 8)[0]
            c, n = struct.unpack_from(e + "II", d, off)
            s.cubes, s.gloss = g("HHII", off + 8, c * 6), g("IHHI", off + 8 + 72 * c, n)
        s.part = {}  # offset: (kind, bytes in the file's own order)
        def take(off, n, kind):
            old = s.part.get(off)
            if not old or len(old[1]) < n: s.part[off] = (kind, bytes(d[off:off + n]))
        for _, w, h, fmt, off, size in s.tex: take(off, size, "t%d" % fmt if fmt > 2 else "2")
        for b in s.batch: take(b[2], b[3] * s.stride, "v%d" % s.stride); take(b[4], (b[5] & ~STRIP) * 2, "2")
        for _, _, off, n in s.cubes: take(off, n, "2")
        for b, _, _, off in s.gloss:
            if off: take(off, s.batch[b][3] * 8, "2")
        if e == ">": s.part = {k: (kind, swap(b, kind)) for k, (kind, b) in s.part.items()}

    def save(s, e):
        nt, nc, nb = len(s.tex), len(s.chunk), len(s.batch)
        brec, crec = "HHIIIIBBHHH" if s.stride == 32 else "HHIIII", "6f%dI" % (len(s.chunk[0]) - 6 if nc else 3)
        to = 32
        co = to + 64 * nt
        bo = co + nc * struct.calcsize(e + crec)
        at = bo + nb * struct.calcsize(e + brec)
        new, body = {0: 0}, []
        for off, (kind, b) in s.part.items():
            pad = -at % 16
            body += [bytes(pad), swap(b, kind) if e == ">" else b]
            new[off] = at + pad
            at += pad + len(b)
        out = [struct.pack(e + "4sIIIfIII", s.magic, nt, nc, nb, s.size, to, co, bo)]
        out += [struct.pack(e + "48sHHIII", *t[:4], new[t[4]], t[5]) for t in s.tex]
        out += [struct.pack(e + crec, *c) for c in s.chunk]
        out += [struct.pack(e + brec, b[0], b[1], new[b[2]], b[3], new[b[4]], *b[5:]) for b in s.batch] + body
        if s.gloss or s.cubes:
            out.append(bytes(-at % 4)); at += -at % 4
            out.append(struct.pack(e + "II", len(s.cubes) // 6, len(s.gloss)))
            out += [struct.pack(e + "HHII", c[0], c[1], new[c[2]], c[3]) for c in s.cubes]
            out += [struct.pack(e + "IHHI", g[0], g[1], g[2], new[g[3]]) for g in s.gloss]
            out.append(struct.pack(e + "I4s", at, b"GLS1"))
        return b"".join(out)


def pot(n): return not n & (n - 1)


def shrink(px, w, h, fmt, most):
    """a 16-bit or RGBA page halved until neither side is over `most`, in its own format"""
    a = rgba(px, w, h, fmt).astype(np.uint32)
    while max(a.shape[:2]) > most and min(a.shape[:2]) > 1:
        a = a[0::2] + a[1::2]
        a = (a[:, 0::2] + a[:, 1::2] + 2) // 4
    h, w = a.shape[:2]
    if fmt == 16: return w, h, a.astype(np.uint8).tobytes()
    out, shift = np.zeros((h, w), np.uint32), 16
    for c, b in enumerate(BITS[fmt]):
        if b: shift -= b; out |= (a[..., c] * ((1 << b) - 1) + 127) // 255 << shift
    return w, h, out.astype("<u2").tobytes()


def islands(ix, n):
    """each vertex's surface: the least vertex its triangles lead to"""
    lab = np.arange(n)
    while True:
        new, m = lab.copy(), lab[ix].min(1)
        for k in range(3): np.minimum.at(new, ix[:, k], m)
        new = new[new]
        if (new == lab).all(): return lab
        lab = new


def uv_near(p):
    """a map's texture places are 16 bits over a batch's whole reach (render.c wpk_pack): where that is hundreds of repeats the steps were two
    texels and more, and walls and road swam. Every surface is moved by whole repeats to start near 0"""
    used = {}
    for b in p.batch: used[b[2]] = used.get(b[2], 0) + 1
    for b in p.batch:
        if b[0] == 0xffff or b[1] & ~3 or used[b[2]] > 1 or b[5] < 3 or not (pot(p.tex[b[0]][1]) and pot(p.tex[b[0]][2])): continue
        kind, raw = p.part[b[2]]
        v = np.frombuffer(raw, np.uint8).copy()
        uv = v[:b[3] * 24].reshape(-1, 24)[:, 12:20].copy().view("<f4")
        if np.ptp(uv, axis=0).max() < 4: continue
        lab = islands(np.frombuffer(p.part[b[4]][1], "<u2")[:b[5] // 3 * 3].reshape(-1, 3).astype(int), b[3])
        lo = np.full(uv.shape, np.inf, "f4")
        np.minimum.at(lo, lab, uv)
        v[:b[3] * 24].reshape(-1, 24)[:, 12:20] = (uv - np.floor(lo[lab])).astype("<f4").view(np.uint8)
        p.part[b[2]] = kind, v.tobytes()


STRIP = 1 << 31  # in a batch's count of indices: they are one strip, not a list (psp)


def weld(v, stride):
    """each vertex's first one alike"""
    first = {}
    return [first.setdefault(v[i:i + stride], i // stride) for i in range(0, len(v) - stride + 1, stride)]


def faces(ix, to, is_strip=False):
    """the triangles over the welded vertices, those without a surface left out"""
    s = [to[i] for i in np.frombuffer(ix, "<u2").tolist()]
    if is_strip: t = [(s[i + i % 2], s[i + 1 - i % 2], s[i + 2]) for i in range(len(s) - 2)]
    else: t = list(zip(s[0::3], s[1::3], s[2::3]))
    return [x for x in t if x[0] != x[1] != x[2] != x[0]]


def strip(T):
    """triangles as one strip, its pieces joined by triangles without a surface"""
    side = {}  # edge, in its triangle's direction: (triangle, the corner across)
    for i, t in enumerate(T):
        for k in range(3): side.setdefault((t[k], t[k - 2]), []).append((i, t[k - 1]))
    used, out = bytearray(len(T)), []
    for i, t in enumerate(T):
        if used[i]: continue
        best = ()
        for k in range(3):
            s, mine = [t[k], t[k - 2], t[k - 1]], {i}
            while True:
                e = (s[-1], s[-2]) if len(s) % 2 else (s[-2], s[-1])
                n = next(((q, c) for q, c in side.get(e, ()) if not used[q] and q not in mine), None)
                if not n: break
                mine.add(n[0]); s.append(n[1])
            if len(s) > len(best): best, took = s, mine
        for q in took: used[q] = 1
        if out: out += [out[-1], best[0]] + [best[0]] * (len(out) % 2)  # (a piece starts at an even place: that is how its triangles turn)
        out += best
    return out


def strips(p):
    """The PSP's chip draws vertices that lie one after another 4 to 6 times faster than through indices, so the game lays them out in the indices'
    order as it loads (render.c batches_up). A batch that is shorter as a strip becomes one, but not a blended one: its triangles keep their order"""
    done, near = {}, {}
    for i, b in enumerate(p.batch):
        n, k = b[5] // 3 * 3, b[2:6]
        if n < 3 or b[1] & 3: continue
        if k not in done:
            s = strip(faces(p.part[b[4]][1][:n * 2], weld(p.part[b[2]][1][:b[3] * p.stride], p.stride)))
            done[k] = b[4:6]
            if 3 <= len(s) < n:
                done[k] = -200000 - i, len(s) | STRIP
                p.part[done[k][0]] = "2", np.array(s, "<u2").tobytes()
                near.setdefault(b[4], []).append(done[k][0])
        p.batch[i] = (*b[:4], *done[k], *b[6:])
    # (in the file where the list was, after its vertices: a jump there and back a batch made a disc's loading 25 s longer)
    p.part = {k: p.part[k] for at in list(p.part) if at > -200000 for k in (at, *near.get(at, ()))}


def same_faces(p, s, q, t):
    """batch t of q has batch s's triangles, turned the same way"""
    n = t[5] & ~STRIP
    x, ix, iy = q.part[t[2]][1][:t[3] * q.stride], p.part[s[4]][1][:s[5] * 2], q.part[t[4]][1][:n * 2]
    if n == t[5]: return ix == iy
    to, turn = weld(x, q.stride), lambda f: min(f, f[1:] + f[:1], f[2:] + f[:2])
    return sorted(map(turn, faces(ix, to))) == sorted(map(turn, faces(iy, to, True)))


def same_uv(a, b, ix):
    """the vertices alike but for whole repeats, the same for a triangle's three corners"""
    a, b = (np.frombuffer(x, np.uint8).reshape(-1, 24) for x in (a, b))
    if (a[:, :12] != b[:, :12]).any() or (a[:, 20:] != b[:, 20:]).any(): return False
    d = (a[:, 12:20].copy().view("<f4") - b[:, 12:20].copy().view("<f4")).astype(float)
    t = d[np.frombuffer(ix, "<u2").reshape(-1, 3)]
    return bool(np.abs(d - np.rint(d)).max(initial=0) < 1e-4 and np.ptp(t, axis=1).max(initial=0) < 1e-4)


def wpk(d, rel):
    p = Wpk(d)
    psp = CONSOLE == "psp"
    if psp:
        if p.stride == 24: uv_near(p)
        p.cubes, p.gloss, small = [], [], {}
        for i, (name, w, h, fmt, off, size) in enumerate(p.tex):
            if not size or not pot(w) or not pot(h) or max(w, h) <= 256 or fmt not in (0, 1, 2, 16): continue
            k = (off, w, h, fmt)
            if k not in small:
                sw, sh, b = shrink(p.part[off][1], w, h, fmt, 256)
                small[k] = sw, sh, b, -100000 - len(small)
                p.part[small[k][3]] = ("t16", b)
            sw, sh, b, at = small[k]
            p.tex[i] = (name, sw, sh, fmt, at, len(b))
    if True:
        done, names = {}, [t[0].split(b"\0")[0] for t in p.tex]
        # a page with paints, and they, stay as they are: the vinyls are laid over their pixels (render.c wpk_texture_over)
        raw = {n for n in names if re.match(rb"p\d+:", n)}
        raw |= {n.split(b":", 1)[1] for n in raw}
        for i, (name, w, h, fmt, off, size) in enumerate(p.tex):
            if names[i] in raw or not size: continue
            if not pot(w) or not pot(h) or min(w, h) < 16 or fmt not in (0, 1, 2, 16): continue
            k = (off, w, h, fmt)
            if k not in done:
                f, b = dxt(p.part[off][1], w, h, fmt)
                done[k] = f, b, -len(done) - 1  # (a place of its own, moved by save)
                p.part[done[k][2]] = ("t%d" % f, b)
            f, b, at = done[k]
            p.tex[i] = (name, w, h, f, at, len(b))
        if psp: strips(p)
        used = {t[4] for t in p.tex} | {b[2] for b in p.batch} | {b[4] for b in p.batch} | {c[2] for c in p.cubes} | {g[3] for g in p.gloss}
        p.part = {k: v for k, v in p.part.items() if k in used}
    return p.save("<" if psp else ">")


def wpk_check(a, b, rel):
    p, q = Wpk(a), Wpk(b, "<" if CONSOLE == "psp" else ">")
    if CONSOLE == "psp":  # (its textures are halved: their sizes only, then all the rest)
        p.cubes, p.gloss = [], []
        if any(t[5] and pot(t[1]) and pot(t[2]) and max(u[1], u[2]) > 256 for t, u in zip(p.tex, q.tex)): return "texture size"
        p.tex = []; q.tex = []
    if len(p.tex) != len(q.tex) or p.chunk != q.chunk or p.size != q.size: return "tables"
    worst = 99
    for t, u in zip(p.tex, q.tex):
        x, y = p.part[t[4]][1], q.part[u[4]][1]
        if t[:3] != u[:3]: return "texture table"
        if t[3] == u[3]:
            if x[:t[5]] != y[:t[5]]: return "texture %s" % t[0]
            continue
        g, r = rgba(x, t[1], t[2], t[3]).astype(float), undxt(y, t[1], t[2], u[3]).astype(float)
        seen = g[..., 3] >= 128 if u[3] == 10 else np.ones(g.shape[:2], bool)
        if seen.any(): worst = min(worst, 10 * np.log10(65025 / max(((g - r)[seen] ** 2).mean(), 1e-3)))
    for s, t in zip(p.batch, q.batch):
        if s[:2] + s[3:4] + s[6:] != t[:2] + t[3:4] + t[6:]: return "batch table"
        x, y, ix = p.part[s[2]][1][:s[3] * p.stride], q.part[t[2]][1][:s[3] * p.stride], p.part[s[4]][1][:s[5] * 2]
        if not same_faces(p, s, q, t) or (x != y and not (CONSOLE == "psp" and p.stride == 24 and same_uv(x, y, ix))): return "batch"
    for s, t in zip(p.cubes, q.cubes):
        if p.part[s[2]][1][:s[3]] != q.part[t[2]][1][:s[3]]: return "cube"
    for s, t in zip(p.gloss, q.gloss):
        if s[:3] != t[:3] or (s[3] and p.part[s[3]][1][:p.batch[s[0]][3] * 8] != q.part[t[3]][1][:p.batch[s[0]][3] * 8]): return "gloss"
    if worst < 24: print("  %s: worst texture %.1f dB" % (rel, worst))
    return None


def w4(d, at, n): return struct.pack(">%dI" % n, *struct.unpack_from("<%dI" % n, d, at))


def anims(t, ids):
    """the animation table's words and shorts turned round"""
    out, at = [], 0
    if ids: n = struct.unpack_from("<I", t)[0]; out.append(w4(t, 0, n + 1)); at = 4 + 4 * n
    n = struct.unpack_from("<I", t, at)[0]
    out.append(w4(t, at, 1)); at += 4
    for _ in range(n):
        nf, nr = struct.unpack_from("<II", t, at + 48)
        out += [t[at:at + 48], w4(t, at + 48, 2 + 2 * nf)]
        at += 56 + 8 * nf
        r = np.frombuffer(t, [("a", "<u2", 2), ("b", "<u4", 6), ("c", "<u2", 8)], nr, at)
        out.append(r.astype([("a", ">u2", 2), ("b", ">u4", 6), ("c", ">u2", 8)]).tobytes()); at += 44 * nr
    assert at == len(t), "animation table: %d of %d" % (at, len(t))
    return b"".join(out)


def menu(d, rel):
    n, at, out = struct.unpack_from("<I", d, 4)[0], 8, [d[:4], w4(d, 4, 1)]
    for _ in range(n):
        w, h = struct.unpack_from("<HH", d, at + 4)
        z = struct.unpack_from("<I", d, at + 8)[0]
        out += [w4(d, at, 1), struct.pack(">HHI", w, h, z), d[at + 12:at + 12 + (z or w * h * 4)]]
        at += 12 + (z or w * h * 4)
    t = d[at:]
    if t[:4] == b"\xff" * 4: t = zlib.decompress(t[12:])
    if t:
        t = anims(t, rel == "menu_extra.bin")
        z = zlib.compress(t, 6)
        out += [struct.pack(">III", 0xFFFFFFFF, len(t), len(z)), z]
    return b"".join(out)


def psp_menu(d, rel):
    """menu.bin or menu_extra.bin with its pictures at half size as 4444 (565 when opaque), dithered, and no animations (menu.anm).
    "WMP3": all the headers first, then the pictures (the game reads the headers at start: 11167 seeks took 8 s)"""
    n, at, head, out = struct.unpack_from("<I", d, 4)[0], 8, [b"WMP3" + d[4:8]], []
    grid = np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]], np.uint32)
    for _ in range(n):
        w, h, z = struct.unpack_from("<HHI", d, at + 4)
        px = d[at + 12:at + 12 + (z or w * h * 4)]
        a = np.frombuffer(zlib.decompress(px) if z else px, np.uint8).reshape(h, w, 4).astype(np.uint32)
        a = np.pad(a, ((0, h & 1), (0, w & 1), (0, 0)), "edge")
        al = a[..., 3:]
        q = np.concatenate([a[..., :3] * al, al], 2)  # (colours by their opacity: no dark rims)
        q = q[0::2] + q[1::2]; q = q[:, 0::2] + q[:, 1::2]
        b = np.concatenate([q[..., :3] // np.maximum(q[..., 3:], 1), q[..., 3:] // 4], 2)
        t = np.tile(grid, (b.shape[0] // 4 + 1, b.shape[1] // 4 + 1))[:b.shape[0], :b.shape[1], None]
        full = al.min() == 255  # opaque: 565, told by the stream's own level (anm.c texture)
        top = np.array([31, 63, 31, 1] if full else [15] * 4, np.uint32)
        b = np.minimum((b * top * 16 + t * 255) // (255 * 16), top)
        b = b[..., 0] << 11 | b[..., 1] << 5 | b[..., 2] if full else b[..., 0] << 12 | b[..., 1] << 8 | b[..., 2] << 4 | b[..., 3]
        v = zlib.compress(b.astype("<u2").tobytes(), 9 if full else 6)
        head.append(d[at:at + 8] + struct.pack("<I", len(v))); out.append(v)
        at += 12 + (z or w * h * 4)
    return b"".join(head + out)


def psp_anims():
    """menu.anm: both files' animations, to be read a frame at a time: u32 count; { name[48]; u32 frames, records, place, sprites } each;
    then at its place the frames' (start, count), the records, the sprites it uses (u16)"""
    ids, anims = [], []
    for f in ("menu.bin", "menu_extra.bin"):
        d = unwpz(open(source(f), "rb").read())
        n, at, mine = struct.unpack_from("<I", d, 4)[0], 8, []
        for _ in range(n):
            i, w, h, z = struct.unpack_from("<iHHI", d, at)
            mine.append(i); at += 12 + (z or w * h * 4)
        ids += mine if not ids else [i for k, i in enumerate(mine) if i not in set(ids)]
        t, at, to = d[at:], 0, None
        if t[:4] == b"\xff" * 4: t = zlib.decompress(t[12:])
        if f == "menu_extra.bin":
            n = struct.unpack_from("<I", t)[0]
            last = {i: k for k, i in enumerate(ids)}
            to = np.array([last.get(i, 0xFFFF) for i in struct.unpack_from("<%di" % n, t, 4)] + [0xFFFF], np.uint16)
            at = 4 + 4 * n
        n = struct.unpack_from("<I", t, at)[0]; at += 4
        for _ in range(n):
            nf, nr = struct.unpack_from("<II", t, at + 48)
            name, fr = t[at:at + 48], t[at + 56:at + 56 + 8 * nf]
            at += 56 + 8 * nf
            r = np.frombuffer(t, np.uint8, 44 * nr, at).reshape(nr, 44).copy(); at += 44 * nr
            sp = r[:, :2].copy().view("<u2")[:, 0]
            if to is not None: sp = to[np.minimum(sp, len(to) - 1)]; r[:, :2] = sp.astype("<u2").view(np.uint8).reshape(nr, 2)
            u, first = np.unique(sp, return_index=True)
            anims.append((name, nf, nr, fr + r.tobytes(), u[np.argsort(first)].astype("<u2")))
    at, head, body = 4 + 64 * len(anims), [struct.pack("<I", len(anims))], []
    for name, nf, nr, b, u in anims:
        head.append(name + struct.pack("<4I", nf, nr, at, len(u)))
        b += u.tobytes(); b += bytes(-len(b) % 4)
        body.append(b); at += len(b)
    return b"".join(head + body)


def meters(d, rel):
    n, rec = struct.unpack_from("<I", d, 8)[0], 16 if d[:4] == b"WMZ2" else 12
    table = next(at for at in range(12, len(d) - rec, 2) if struct.unpack_from("<I", d, at + 8)[0] == at + rec * n)
    end = table + rec * n
    return d[:4] + w4(d, 4, 2) + swap(d[12:table], "2") + swap(d[table:end], "4") + d[end:]


def hud(d, rel):
    n, at, out = struct.unpack_from("<I", d, 4)[0], 8, [d[:4], w4(d, 4, 1)]
    for _ in range(n):
        w, h = struct.unpack_from("<II", d, at + 32)
        out += [d[at:at + 32], w4(d, at + 32, 2), d[at + 40:at + 40 + w * h * 4]]
        at += 40 + w * h * 4
    return b"".join(out)


def navi(d, rel):
    h = struct.unpack_from("<5I", d, 4)
    at = 24 + 4 * (h[0] * h[1] + h[2] * h[3])
    out = [d[:4], w4(d, 4, 5), d[24:at]]
    for _ in range(h[4]):
        nv, ni = struct.unpack_from("<II", d, at + 4)
        out += [swap(d[at:at + 2], "2"), d[at + 2:at + 4], w4(d, at + 4, 2), swap(d[at + 12:at + 12 + 24 * nv], "v24")]
        at += 12 + 24 * nv
        out.append(swap(d[at:at + 2 * ni], "2")); at += 2 * ni
    return b"".join(out)


def vpk(d, rel):
    n, np_ = struct.unpack_from("<II", d, 4)
    at = 12 + 192 + 32
    out = [d[:4], w4(d, 4, 2), d[12:at]]
    for i in range(n): out += [d[at + 12 * i:at + 12 * i + 8], w4(d, at + 12 * i + 8, 1)]
    at += 12 * n
    return b"".join(out + [w4(d, at, 2 * np_), d[at + 8 * np_:]])


def mp3(d, rel):
    """a song for the PSP's own MP3 decoder: no tags, then "FURA" and its samples (bgm_ogg.c), so it can turn without a gap"""
    pcm = subprocess.run(["ffmpeg", "-v", "error", "-i", "-", "-f", "s16le", "-ac", "2", "-ar", "44100", "-"], input=d, stdout=subprocess.PIPE, check=True).stdout
    b = subprocess.run(["ffmpeg", "-v", "error", "-f", "s16le", "-ac", "2", "-ar", "44100", "-i", "-", "-c:a", "libmp3lame", "-b:a", "96k", "-write_xing", "0", "-id3v2_version", "0", "-f", "mp3", "-"], input=pcm, stdout=subprocess.PIPE, check=True).stdout
    return b + b"FURA" + struct.pack("<I", len(pcm) // 4)


def kind(rel):
    if rel.endswith(".wpk"): return wpk
    if rel.endswith(".mp3"): return mp3
    if CONSOLE == "psp": return psp_menu if rel in ("menu.bin", "menu_extra.bin") else None
    if rel in ("menu.bin", "menu_extra.bin"): return menu
    if rel == "meters.bin": return meters
    if rel == "hud.bin": return hud
    if re.fullmatch(r"navi\w*\.bin", rel): return navi
    if re.fullmatch(r"lights\w*\.bin", rel): return lambda d, r: d[:4] + swap(d[4:], "4")
    if rel.endswith(".vpk"): return vpk
    return None


CITIES = ('tokyo', 'oosaka', 'nagoya', 'fukuoka', 'hakone')
SPLIT = ['split/%s%s.wpk' % (c, n) for c in CITIES for n in ('', '_night')]  # (ps3: the maps without buildings, for split-screen)


def source(rel):
    if rel in SPLIT: rel = rel[6:]
    if rel.endswith(".mp3"): return os.path.join(R, "output/data", rel[:-3] + "ogg")
    m = os.path.join(R, "output/mini/data", rel)
    return m if CONSOLE == "psp" or rel in ("menu.bin", "menu_extra.bin", "meters.bin") and os.path.exists(m) else os.path.join(R, "output/data", rel)


def job(a):
    rel, out, check = a
    src, dst, f = source(rel), os.path.join(out, rel), kind(rel)
    if not check and os.path.lexists(dst) and (not f or os.path.getmtime(dst) >= max(os.path.getmtime(src), os.path.getmtime(__file__))) and (f or os.path.realpath(dst) == os.path.realpath(src)): return None
    if not f:  # the same bytes: a link
        if check: return None if os.path.realpath(dst) == os.path.realpath(src) else "%s: not the source" % rel
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        if os.path.lexists(dst): os.remove(dst)
        os.symlink(src, dst)
        return None
    d = unwpz(open(src, "rb").read())
    if rel in SPLIT: d = drop_buildings(d)
    if check:
        b = open(dst, "rb").read()
        why = wpk_check(d, b, rel) if f is wpk else None if f(d, rel) == b else "differs"
        return why and "%s: %s" % (rel, why)
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    b = f(d, rel)
    open(dst + ".part", "wb").write(b)
    os.replace(dst + ".part", dst)
    return None


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("console", choices=["ps3", "psp"]); p.add_argument("--check", action="store_true"); p.add_argument("--only", default="")
    o = p.parse_args()
    so = os.path.join(E, "common", "bc.so")
    if not os.path.exists(so) or os.path.getmtime(so) < os.path.getmtime(so[:-2] + "c"):
        subprocess.run(["gcc", "-O3", "-march=native", "-shared", "-fPIC", "-o", so, so[:-2] + "c", "-lm"], check=True)
    src, out = os.path.join(R, "output/data"), os.path.join(E, o.console, "data")
    rels = sorted(os.path.relpath(os.path.join(b, f), src) for b, _, fs in os.walk(src) for f in fs)
    if CONSOLE == "ps3": rels += SPLIT
    if CONSOLE == "psp":  # (without them the game plays the Oggs, slower)
        if "libmp3lame" in subprocess.run(["ffmpeg", "-v", "error", "-encoders"], stdout=subprocess.PIPE, text=True).stdout: rels += [r[:-3] + "mp3" for r in rels if re.match(r"sound/bgm/.*\.ogg$", r)]
        else: print("this ffmpeg makes no MP3s: the music will cost the PSP's game a sixth of its time")
    rels = [r for r in rels if not SKIP.match(r) and os.path.exists(source(r))]
    if not o.only:  # what an earlier run made and the source has not any more
        for b, _, fs in os.walk(out):
            for f in fs:
                r = os.path.relpath(os.path.join(b, f), out)
                if r not in rels and r != "menu.anm":
                    print("%s: %s" % (r, "not in the source" if o.check else "removed"))
                    if not o.check: os.remove(os.path.join(b, f))
    rels = [r for r in rels if re.search(o.only, r)]
    rels.sort(key=lambda r: -os.path.getsize(source(r)))
    bad = 0
    with ProcessPoolExecutor(min(12, os.cpu_count())) as ex:
        for r in ex.map(job, [(r, out, o.check) for r in rels]):
            if r: print(r); bad += 1
    if CONSOLE == "psp" and re.search(o.only, "menu.bin"):
        b, f = psp_anims(), os.path.join(out, "menu.anm")
        if not o.check: open(f, "wb").write(b)
        elif open(f, "rb").read() != b: print("menu.anm differs"); bad += 1
    print("%d files, %d bad" % (len(rels), bad))
    return bool(bad)


if __name__ == "__main__": sys.exit(main())
