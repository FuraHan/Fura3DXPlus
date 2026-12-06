"""The stage's moving scenery (the arcade's clStageEffectObjectManager): the planes, the airships, the helicopter, the monorails, the Yurikamome,
the Nagoya trains, the tanker and the water bus that go by along their routes, and the fireworks' places, for src/stagefxdb.h and data/stagefx/.

How the arcade does it (Export 3DX+ addresses, the Japan build the same code elsewhere; every table below is found from the exported symbols, so
either build works):
  nsStageEffectObject::StageObjectCheckAwakeStageEffect / clStageEffectObjectManager::update (0x860ad64): a table of 94 triggers (0x93e0100,
    28 bytes: object type, EAreaId, from (m), has an end, to (m), day (0 morning, 1 night, 2 both), category (0 trace, 1 misc)); while the race
    runs (play state 2) the player's place (CSeq::GetInfoMyCarPlace: area, odometer in mm) wakes each one once as it comes into its stretch.
  nsStageEffectData::TraceObjectTypeGetFrom... / MiscObjectTypeGetFram...: the type to its trace detail (27) or misc detail (67).
  clStageTraceObjectManager: per detail (0x9781c60, 24 bytes: detail, kind, instance, route points, frames, scale) one object: its model
    (morning or night, clTraceObjectManager's table by kind), its route (a group of the kind's route IGB named for the instance, its
    igTransforms A_01, A_02 ... the points) and a rotation per point (degrees; arrays a static initializer fills). awake shows it at the first
    point; update (0x8611ac8) moves it a step a frame, each leg taking frames / (points - 1) frames, the rotation turning the same way, the
    matrix R(rotation) * S(scale) * T(position); past the last point it is hidden.
  clStageMiscObjectManager::awake: misc details 0..3 are the fireworks, shown at one of four places (a static initializer's table).

usage: pack_stagefx.py <arcade root (has main, data/)> <data dir> <header (src/stagefxdb.h)>
"""
import os as _os, sys as _sys
_sys.path.insert(0, _os.path.dirname(_os.path.abspath(__file__)))
_sys.path.insert(0, _os.path.join(_os.path.dirname(_os.path.abspath(__file__)), '..'))
import os
import struct
import sys

import numpy as np
from capstone import Cs, CS_ARCH_X86, CS_MODE_32
from capstone import x86_const as X

import pack
import scene
from igb import IGB


class Elf:
    def __init__(self, path):
        d = self.d = open(path, "rb").read()
        phoff = struct.unpack_from("<I", d, 0x1c)[0]
        phentsize, phnum = struct.unpack_from("<HH", d, 0x2a)
        self.segs = []
        for i in range(phnum):
            t, o, va, pa, fs, ms, fl, al = struct.unpack_from("<8I", d, phoff + i * phentsize)
            if t == 1:
                self.segs.append((va, o, fs))
        shoff = struct.unpack_from("<I", d, 0x20)[0]
        shentsize, shnum, shstrndx = struct.unpack_from("<HHH", d, 0x2e)
        secs = [struct.unpack_from("<10I", d, shoff + i * shentsize) for i in range(shnum)]
        nm = lambda off, base: d[base + off:d.index(b"\0", base + off)].decode()
        self.sec = {nm(s[0], secs[shstrndx][4]): s for s in secs}
        dynsym, dynstr = self.sec[".dynsym"], self.sec[".dynstr"]
        self.sym = {}
        for i in range(dynsym[5] // 16):
            st_name, st_value, st_size, st_info, _, st_shndx = struct.unpack_from("<IIIBBH", d, dynsym[4] + i * 16)
            if st_value and st_shndx and (st_info & 0xf) == 2:
                self.sym[nm(st_name, dynstr[4])] = st_value
        self.addrs = sorted(set(self.sym.values()))
        self.md = Cs(CS_ARCH_X86, CS_MODE_32)
        self.md.detail = True

    def off(self, va):
        for v, o, fs in self.segs:
            if v <= va < v + fs:
                return o + va - v
        return None

    def u32(self, va):
        return struct.unpack_from("<I", self.d, self.off(va))[0]

    def i32(self, va):
        return struct.unpack_from("<i", self.d, self.off(va))[0]

    def f32(self, va):
        return struct.unpack_from("<f", self.d, self.off(va))[0]

    def cstr(self, va):
        o = self.off(va)
        if o is None:
            return None
        return self.d[o:self.d.index(b"\0", o)].decode("latin1")

    def func(self, name):
        """the instructions of the exported function name (to the next symbol)"""
        a = self.sym[name]
        import bisect
        i = bisect.bisect_right(self.addrs, a)
        end = self.addrs[i] if i < len(self.addrs) else a + 0x4000
        o = self.off(a)
        return list(self.md.disasm(self.d[o:o + (end - a)], a))


def imm_of(ins, k=-1):
    ops = ins.operands
    return ops[k].imm if ops and ops[k].type == X.X86_OP_IMM else None


def mem_disp(ins, k):
    op = ins.operands[k]
    return op.mem.disp if op.type == X.X86_OP_MEM else None


def first(insns, pred):
    for i in insns:
        r = pred(i)
        if r is not None:
            return r
    raise SystemExit("pack_stagefx: a pattern was not found (another build of the game?)")


# ---- the tables
def triggers(e):
    f = e.func("_ZN19nsStageEffectObject32StageObjectCheckAwakeStageEffectE7EAreaIdfi")
    base = first(f, lambda i: imm_of(i) if i.mnemonic == "mov" and i.op_str.startswith("eax, 0x") else None)
    count = first(f, lambda i: imm_of(i) if i.mnemonic == "cmp" and i.op_str.startswith("ecx, 0x") else None)
    out = []
    for k in range(count):
        a = base + 28 * k
        out.append(dict(type=e.i32(a), area=e.i32(a + 4), start=e.f32(a + 8), has_end=e.i32(a + 12), end=e.f32(a + 16), day=e.i32(a + 20),
                        cat=e.i32(a + 24)))
    return out


def typemap(e, name, step=8):
    f = e.func(name)
    base = first(f, lambda i: mem_disp(i, 0) if i.mnemonic == "cmp" and i.operands[0].type == X.X86_OP_MEM and i.operands[0].mem.scale == 8 else None)
    count = first(f, lambda i: imm_of(i) if i.mnemonic == "cmp" and i.op_str.startswith("eax, 0x") else None)
    return {e.i32(base + 8 * k): e.i32(base + 8 * k + 4) for k in range(count)}


def trace_details(e):
    f = e.func("_ZN25clStageTraceObjectManager5awakeEN17nsStageEffectData25emEffectTraceObjectDetailE")
    base = first(f, lambda i: imm_of(i) if i.mnemonic == "mov" and i.op_str.startswith("edx, 0x") else None)
    out = []
    for k in range(0x1b):
        a = base + 24 * k
        out.append(dict(detail=e.i32(a), kind=e.i32(a + 4), inst=e.i32(a + 8), points=e.i32(a + 12), frames=e.i32(a + 16), scale=e.f32(a + 20)))
    return out


def kind_models(e):
    """per kind its model names: [instance + night * instances]"""
    f = e.func("_ZN20clTraceObjectManagerC2EN18nsStageTraceObject17emEffectTraceTypeEiPKcPKS3_PN3Gap4Math7igVec3fE")
    scaled = [i for i in f if i.mnemonic == "mov" and len(i.operands) == 2 and i.operands[1].type == X.X86_OP_MEM and i.operands[1].mem.scale == 4
              and i.operands[1].mem.disp > 0x9000000]
    counts, arrays = scaled[0].operands[1].mem.disp, scaled[1].operands[1].mem.disp
    out = []
    for t in range(9):
        n = e.i32(counts + 4 * t)
        arr = e.u32(arrays + 4 * t)
        out.append([e.cstr(e.u32(arr + 4 * k)) for k in range(n)])
    return out


def point_names(e):
    f = e.func("_ZN20clTraceObjectManager13clTraceObjectC1EjPKcS2_S2_N18nsStageTraceObject17tdEffectFrameDataEPN3Gap4Math7igVec3fE")
    base = first(f, lambda i: i.operands[1].mem.disp if i.mnemonic == "mov" and len(i.operands) == 2 and i.operands[1].type == X.X86_OP_MEM
                 and i.operands[1].mem.scale == 4 and i.operands[1].mem.disp > 0x9000000 else None)
    return [e.cstr(e.u32(base + 4 * k)) for k in range(11)]


DIRECT_KIND = {"jairo_route": 5, "mono_route": 6, "nk_train_root": 7, "fk_airplane_route": 8}


def kinds(e):
    """per kind: its route IGB, the instances' group names (an array of char *) and its rotations' array (the static initializer's)"""
    f = e.func("_ZN25clStageTraceObjectManagerC1Ev")
    out = {}
    stack = {}
    last_names = None
    for i in f:
        if i.mnemonic == "mov" and len(i.operands) == 2 and i.operands[0].type == X.X86_OP_MEM and i.operands[0].mem.base == X.X86_REG_ESP \
                and i.operands[1].type == X.X86_OP_IMM:
            stack[i.operands[0].mem.disp] = i.operands[1].imm
        if i.mnemonic == "mov" and len(i.operands) == 2 and i.operands[1].type == X.X86_OP_MEM and i.operands[1].mem.scale == 4 \
                and i.operands[1].mem.index == X.X86_REG_EDI and i.operands[1].mem.disp > 0x9000000:
            last_names = i.operands[1].mem.disp
        if i.mnemonic == "call":
            route = e.cstr(stack.get(0xc, 0)) if stack.get(0xc) else None
            if route and route.endswith(".igb") and 4 in stack and 8 in stack:  # clTraceObjectManager(type, count, route, names, rotations)
                out[stack[4]] = dict(route=route, names=stack[0x10], rot=stack[0x14])
            route = e.cstr(stack.get(0x10, 0)) if stack.get(0x10) else None
            if route and route.endswith(".igb") and 0x20 in stack:  # clTraceObject(id, model, route, name, frame data, rotations)
                k = DIRECT_KIND.get(os.path.splitext(os.path.basename(route))[0])
                if k is not None:
                    out[k] = dict(route=route, names=last_names, rot=stack[0x20])
            stack = {}
    return out


# ---- the static initializers: their constant stores, evaluated
class Emu:
    REGS = {X.X86_REG_EAX: 0, X.X86_REG_EBX: 0, X.X86_REG_ECX: 0, X.X86_REG_EDX: 0, X.X86_REG_ESI: 0, X.X86_REG_EDI: 0}

    def __init__(self, e):
        self.e = e
        self.mem = {}

    def run(self, start, limit=4000):
        e, md = self.e, self.e.md
        r = dict(self.REGS)
        xmm = {}
        flags = None
        pc = start
        for _ in range(limit):
            o = e.off(pc)
            ins = next(md.disasm(e.d[o:o + 16], pc), None)
            if ins is None:
                return
            nxt = pc + ins.size
            m, ops = ins.mnemonic, ins.operands

            def val(op):
                if op.type == X.X86_OP_IMM:
                    return op.imm & 0xffffffff
                if op.type == X.X86_OP_REG:
                    if op.reg in r:
                        return r[op.reg]
                    if X.X86_REG_XMM0 <= op.reg <= X.X86_REG_XMM7:
                        return xmm.get(op.reg, 0)
                    return 0
                if op.type == X.X86_OP_MEM and op.mem.base == 0 and op.mem.index == 0:
                    a = op.mem.disp & 0xffffffff
                    if a in self.mem:
                        return self.mem[a]
                    return e.u32(a) if e.off(a) is not None else 0
                return 0

            if m in ("mov", "movss", "movd"):
                if ops[0].type == X.X86_OP_REG:
                    if ops[0].reg in r:
                        r[ops[0].reg] = val(ops[1])
                    elif X.X86_REG_XMM0 <= ops[0].reg <= X.X86_REG_XMM7:
                        xmm[ops[0].reg] = val(ops[1])
                elif ops[0].type == X.X86_OP_MEM and ops[0].mem.base == 0 and ops[0].mem.index == 0:
                    self.mem[ops[0].mem.disp & 0xffffffff] = val(ops[1])
            elif m == "xor" and ops[0].type == X.X86_OP_REG and ops[1].type == X.X86_OP_REG and ops[0].reg == ops[1].reg and ops[0].reg in r:
                r[ops[0].reg] = 0
            elif m == "xorps" and ops[0].reg == ops[1].reg:
                xmm[ops[0].reg] = 0
            elif m == "cmp":
                flags = (val(ops[0]) - val(ops[1])) & 0xffffffff
            elif m in ("je", "jne"):
                if (flags == 0) == (m == "je"):
                    nxt = ins.operands[0].imm
            elif m == "jmp":
                if ops[0].type != X.X86_OP_IMM:
                    return
                nxt = ops[0].imm
            elif m in ("ret", "leave"):
                if m == "ret":
                    return
            # (push, pop, sub esp, call: the stack and the library's guards, nothing the tables need)
            pc = nxt


def static_floats(e, lo, hi):
    """the words a static initializer stores in [lo, hi): run each .ctors entry that writes there"""
    ctors = e.sec[".ctors"]
    entries = struct.unpack_from("<%dI" % (ctors[5] // 4), e.d, ctors[4])
    out = {}
    for ent in entries:
        if ent in (0, 0xffffffff) or e.off(ent) is None:
            continue
        o = e.off(ent)
        # (a quick look first: does the code near it write into [lo, hi)? The entry is a stub that jumps back to the body before it)
        blob = e.d[max(0, o - 0x1800):o + 0x1800]
        if not any(struct.pack("<I", a) in blob for a in range(lo, hi, 4)):
            continue
        emu = Emu(e)
        emu.run(ent)
        for a, v in emu.mem.items():
            if lo <= a < hi:
                out[a] = v
    return out


def fireworks(e):
    """the four fireworks' places: clStageMiscObjectManager::awake compares the detail with a table's ids (16 bytes: id, x, y, z)"""
    f = e.func("_ZN24clStageMiscObjectManager5awakeEN17nsStageEffectData24emEffectMiscObjectDetailE")
    base = first(f, lambda i: mem_disp(i, 1) if i.mnemonic == "cmp" and i.op_str.startswith("esi, dword ptr [0x") else None)
    words = static_floats(e, base, base + 64)
    fl = lambda a: struct.unpack("<f", struct.pack("<I", words.get(a, 0)))[0]
    return [dict(id=words.get(base + 16 * k, k), pos=(fl(base + 16 * k + 4), fl(base + 16 * k + 8), fl(base + 16 * k + 12))) for k in range(4)]


def train_models(e):
    """clTrain::clTrain: its model by clWorkSpace::getDayTimeSelect (0 morning, 1 night), a table of two names"""
    f = e.func("_ZN7clTrainC2Ev")
    base = first(f, lambda i: i.operands[1].mem.disp if i.mnemonic == "mov" and len(i.operands) == 2 and i.operands[1].type == X.X86_OP_MEM
                 and i.operands[1].mem.scale == 4 and i.operands[1].mem.disp > 0x9000000 else None)
    return [os.path.splitext(os.path.basename(e.cstr(e.u32(base + 4 * k))))[0] for k in range(2)]


def oncomer_lamps(e, root):
    """nsCarDispManager::clOnComerCarManager's ctor: the oncoming cars' headlight model (data/effect/car_frontlight2.igb) and, per
    traffic model (its table of the four body_com.igb: NZE121, KZH100G, Truck, RC2), the HL_NULL_L1 and HL_NULL_R1 transforms' own
    translations (getTransform(name)'s matrix): the lamps' places in the car's space"""
    f = None
    for name in ("_ZN16nsCarDispManager19clOnComerCarManagerC1Ei", "_ZN16nsCarDispManager19clOnComerCarManagerC2Ei"):
        if name in e.sym:
            f = e.func(name)
            break
    if f is None:
        return None
    strs = []
    for i in f:
        for op in i.operands:
            v = op.imm if op.type == X.X86_OP_IMM else op.mem.disp if op.type == X.X86_OP_MEM and op.mem.base == 0 and op.mem.index == 0 else None
            if v is None or v < 0x9000000:
                continue
            for a in (v, e.u32(v) if e.off(v) is not None else None):
                s = e.cstr(a) if a is not None and e.off(a) is not None else None
                if s and (s.startswith("HL_NULL") or s.endswith("frontlight2.igb")) and s not in strs:
                    strs.append(s)
    table = first(f, lambda i: i.operands[1].mem.disp if i.mnemonic == "mov" and len(i.operands) == 2 and i.operands[1].type == X.X86_OP_MEM
                  and i.operands[1].mem.scale == 4 and i.operands[1].mem.disp > 0x9000000 else None)
    bodies = [e.cstr(e.u32(table + 4 * k)) for k in range(4)]
    light = next((s for s in strs if s.endswith(".igb")), None)
    nulls = [s for s in strs if s.startswith("HL_NULL")]
    if not light or len(nulls) < 2:
        return None
    places = []
    for b in bodies:
        g = IGB(os.path.join(root, b))
        at = {}
        for o in g.of_type("igTransform"):
            n = g.string(o[2]) if o[2] is not None else ""
            if n in nulls[:2] and n not in at:
                at[n] = tuple(np.frombuffer(o[8].raw, "<f4").reshape(4, 4)[3, :3].astype(float))
        places.append([at.get(n, (0.0, 0.0, 0.0)) for n in nulls[:2]])
    return dict(light=light, nulls=nulls[:2], bodies=bodies, places=places)


def cfl(x, digits):
    """a C float constant of x to digits significant figures"""
    t = "%.*g" % (digits, 0.0 if abs(x) < 1e-7 else float(x))
    return (t if "." in t or "e" in t else t + ".0") + "f"


# ---- the fireworks' two models (clFireWorkManager): their quads by frame
FW_FILES = ("fireworks01", "fireworks02")  # (the burst, the trail: the manager's +0x58 and +0x6c models)
# the colour nodes the manager finds by name (its ctor: getNode(name, igAttrSet) and the igColorAttr in it), in its order: the burst's four
# (+0x5c..), the trail's seven (+0x70..)
FW_GROUPS = (("fw00", "fw01", "fw02", "fw03"), ("fw01", "fw02", "fw03", "fw04", "fw05", "fw06", "fw07"))
# the frames each model is shown at: setAnimFrame(frame * 10 ms); the burst's frame runs 0..267 (past 266 it is done), the trail's 1..120
FW_FRAMES = (268, 121)


class _Seq:
    """an igTransform's own matrix at t s (its igTransformSequence: these files' at slot 10)"""

    def __init__(self, f, o):
        import pack_battle as pb
        self.pb = pb
        self.static = np.frombuffer(o[8].raw, "<f4").reshape(4, 4).astype(np.float64)
        self.seq = None
        self.dur = 0.0
        sq = f.ref(o[10]) if o[10] is not None else None
        if sq is not None and sq.type.startswith("igTransformSequence"):
            if sq[18] is not None and sq[18].raw is not None and len(sq[18].raw) == 8:  # (its duration, ns: the loop's length)
                self.dur = struct.unpack("<q", sq[18].raw)[0] / 1e9
            t = pb.lst(f, f.ref(sq[11]), "q", 8)
            self.seq = (t[:, 0] / 1e9 if t is not None else None, pb.lst(f, f.ref(sq[2]), "3f", 12),
                        pb.lst(f, f.ref(sq[3]), "4f", 16), pb.lst(f, f.ref(sq[4]), "3f", 12))

    def local(self, t):
        n = self.pb.Node.__new__(self.pb.Node)
        n.static, n.seq = self.static, self.seq
        return self.pb.Node.local(n, t)


def firework_parts(path, groups, order_of):
    """each geometry of the IGB: (its colour group's index, its texture's index, its transforms (innermost first), its triangles' corners
    (x y z u v))"""
    f = IGB(path)
    parts = []

    def name(o):
        return f.string(o[2]) if o[2] is not None and o[2].type == "String" else ""

    def walk(node, chain, group, image):
        if node is None or node.mem is not None:
            return
        if node.type == "igTransform":
            chain = [_Seq(f, node)] + chain
        attrs = scene.obj_list(f, f.ref(node[8])) if node.type in ("igAttrSet", "igGeometry") else []
        if node.type == "igAttrSet" and name(node) in groups:
            group = groups.index(name(node))
        img = scene.texture_image(f, attrs)
        if img is not None:
            image = img
        if node.type == "igGeometry" and group is not None:
            for a in attrs:
                if a.type.startswith("igGeometryAttr"):
                    va = f.ref(a[4])
                    v = scene.decode_vertices_1_1(f, va) if va.type == "igVertexArray1_1" else scene.decode_vertices(f, va)
                    tris = np.array(scene.decode_indices(f, a, len(v["pos"]))).reshape(-1, 3)
                    pos, uv = np.array(v["pos"], np.float64), np.array(v["uv"], np.float64)
                    corners = [[(*pos[k], *uv[k]) for k in tri] for tri in tris]
                    parts.append((group, order_of(f.string(image[22]) if image is not None else None), chain, corners))
        for child in scene.obj_list(f, f.ref(node[7])):
            walk(child, chain, group, image)

    walk(f.ref(f.of_type("igSceneInfo")[0][5]), [], None, None)
    return parts


def firework_models(root, out_dir):
    """data/stagefx/fireworks.wpk (the two models' textures) and the quads: [(model, group, tex, corners)], and per part its matrix by frame"""
    srcs = [os.path.join(root, "data", "effect", n + ".igb") for n in FW_FILES]
    if not all(os.path.exists(s) for s in srcs):
        print("pack_stagefx: no", srcs, "(no fireworks)")
        return None
    pack.OBJECTS = -1
    textures, order, ms, _ = pack.collect([(2, s) for s in srcs], None, (256, 256, 256))
    pack.write(os.path.join(out_dir, "fireworks.wpk"), textures, order, pack.split_by_chunk(ms, 0), 0)
    out = []
    for m, src in enumerate(srcs):
        for group, tex, chain, corners in firework_parts(src, FW_GROUPS[m], lambda n: order.index(n) if n in order else 0):
            mats = []
            for fr in range(FW_FRAMES[m]):
                t = fr * 0.01
                mm = np.eye(4)
                for s in chain:
                    mm = mm @ s.local(t)  # (row vectors: the innermost first)
                mats.append(mm[:, :3].reshape(-1))  # (the last column is 0 0 0 1)
            out.append(dict(model=m, group=group, tex=tex, corners=corners, mats=mats))
    return out, len(order)


# ---- the birds (clBirdManager)
def bird_table(e):
    """clBirdManager::clBirdManager (0x8615cc8): the birds (a vector of 0x84 / 4), each a 16-byte record (+4 its model, +8 its route's group
    in the route IGB, +0xc its scale), the models' names (a table of pointers), the route points' names (A_00 .. A_10) and the route IGB"""
    f = None
    for name in ("_ZN13clBirdManagerC2Ev", "_ZN13clBirdManagerC1Ev"):
        if name in e.sym:
            f = e.func(name)
            break
    if f is None:
        return None
    size = first(f, lambda i: imm_of(i) if i.mnemonic == "mov" and i.op_str.startswith("dword ptr [esp], 0x") else None)
    rec = sorted({i.operands[1].mem.disp for i in f if i.mnemonic == "mov" and len(i.operands) == 2 and i.operands[1].type == X.X86_OP_MEM
                  and i.operands[1].mem.index == 0 and i.operands[1].mem.base != 0 and i.operands[1].mem.disp > 0x9000000})
    scaled = sorted({i.operands[1].mem.disp for i in f if i.mnemonic == "mov" and len(i.operands) == 2 and i.operands[1].type == X.X86_OP_MEM
                     and i.operands[1].mem.scale == 4 and i.operands[1].mem.disp > 0x9000000})
    route = None
    for i in f:
        v = imm_of(i)
        s = e.cstr(v) if v and v > 0x9000000 and e.off(v) is not None else None
        if s and s.endswith("_route.igb"):
            route = s
    if len(rec) < 3 or not scaled or not route:
        return None
    base = rec[0] - 4  # (+4 the model, +8 the group, +0xc the scale)
    # the scaled tables: the points' names (consecutive pointers from the lowest) and the models' (the one read with the model index)
    pts = scaled[0]
    names = []
    while len(names) < 16:
        s = e.cstr(e.u32(pts + 4 * len(names))) if e.off(pts + 4 * len(names)) is not None else None
        if not s or not s.startswith("A_"):
            break
        names.append(s)
    mtab = next(a for a in scaled if e.cstr(e.u32(a)) and e.cstr(e.u32(a)).endswith(".igb"))
    birds = []
    for k in range(size // 4):
        a = base + 16 * k
        birds.append(dict(model=e.i32(a + 4), group=e.cstr(e.u32(a + 8)), scale=e.f32(a + 12)))
    nm = max(b["model"] for b in birds) + 1
    models = [e.cstr(e.u32(mtab + 4 * m)) for m in range(nm)]
    return dict(birds=birds, models=models, points=names, route=route)


def lua_numbers(path, prefix):
    """data/orvis.lua's prefix1, prefix2 ... (the speeds, km/h, that the speed cameras and the Hakone birds wake at), in order"""
    import re
    vals = {}
    if os.path.exists(path):
        for line in open(path, encoding="latin1"):
            m = re.match(r"\s*%s(\d+)\s*=\s*([-0-9.]+)" % prefix, line)
            if m:
                vals[int(m.group(1))] = float(m.group(2))
    return [vals[k] for k in sorted(vals)]


def bird_models(root, out_dir, models):
    """data/stagefx/birds.wpk (the two models' textures) and each model's parts: their quads (x y z u v) and their texture matrix's
    offset by 60 Hz frame (each group's igTransform is the texture's: igTextureMatrixStateAttr; its sequence loops over its duration)"""
    srcs = [os.path.join(root, m) for m in models]
    if not all(os.path.exists(s) for s in srcs):
        print("pack_stagefx: no", srcs, "(no birds)")
        return None
    pack.OBJECTS = -1
    textures, order, ms, _ = pack.collect([(2, s) for s in srcs], None, (256, 256, 256))
    pack.write(os.path.join(out_dir, "birds.wpk"), textures, order, pack.split_by_chunk(ms, 0), 0)
    out = []
    for m, src in enumerate(srcs):
        f = IGB(src)
        groups = []
        for o in f.of_type("igAttrSet"):
            attrs = scene.obj_list(f, f.ref(o[8]))
            if any(a.type == "igTextureMatrixStateAttr" for a in attrs):
                groups.append(f.string(o[2]))
        for group, tex, chain, corners in firework_parts(src, groups, lambda n: order.index(n) if n in order else 0):
            s = chain[0] if chain else None
            offs = [(0.0, 0.0)]
            if s is not None and s.seq is not None and s.seq[0] is not None:
                times, T = s.seq[0], s.seq[1]
                dur = s.dur if s.dur > 0 else times[-1]
                n = max(1, int(round(dur * 60.0)))
                offs = []
                for fr in range(n):  # (each key held to the next: the keys are the flipbook's frames)
                    k = int(np.searchsorted(times, fr / 60.0 + 1e-6, side="right")) - 1
                    t = T[max(0, min(k, len(T) - 1))]
                    offs.append((float(t[0]), float(t[1])))
            elif s is not None:
                offs = [(float(s.static[3, 0]), float(s.static[3, 1]))]
            out.append(dict(model=m, tex=tex, corners=corners, offs=offs))
    return out, len(order)


def model_parts(path, order_of):
    """each geometry of an IGB: its ancestors' names, its transforms (innermost first; those under an igTextureMatrixStateAttr are the
    texture's, apart), its texture's index, its blend (src, dst; None off), its colour (igColorAttr, else the material's diffuse), and its
    triangles' corners (x y z u v r g b a)"""
    f = IGB(path)
    parts = []

    def name(o):
        try:
            return f.string(o[2]) if o[2] is not None and o[2].type == "String" else ""
        except Exception:
            return ""

    def walk(node, names, chain, tchain, texmat, image, st):
        if node is None or node.mem is not None:
            return
        names = names + [name(node)]
        if node.type == "igTransform":
            if texmat:
                tchain = [_Seq(f, node)] + tchain
            else:
                chain = [_Seq(f, node)] + chain
        attrs = scene.obj_list(f, f.ref(node[8])) if node.type in ("igAttrSet", "igGeometry") else []
        st = dict(st)
        for a in attrs:
            if a.type == "igTextureMatrixStateAttr":
                texmat = bool(a[4].raw[0]) if a[4] is not None else True
            elif a.type == "igBlendStateAttr":
                st["blend"] = bool(a[4].raw[0])
            elif a.type == "igBlendFunctionAttr":
                st["func"] = (struct.unpack("<i", a[4].raw)[0], struct.unpack("<i", a[5].raw)[0])
            elif a.type == "igColorAttr":
                st["color"] = struct.unpack("<4f", a[4].raw)
            elif a.type == "igMaterialAttr" and "color" not in st:
                st["diffuse"] = struct.unpack("<4f", a[5].raw)
        img = scene.texture_image(f, attrs)
        if img is not None:
            image = img
        if node.type == "igGeometry":
            for a in attrs:
                if a.type.startswith("igGeometryAttr"):
                    va = f.ref(a[4])
                    v = scene.decode_vertices_1_1(f, va) if va.type == "igVertexArray1_1" else scene.decode_vertices(f, va)
                    tris = np.array(scene.decode_indices(f, a, len(v["pos"]))).reshape(-1, 3)
                    pos, uv = np.array(v["pos"], np.float64), np.array(v["uv"], np.float64)
                    col = np.array(v["color"], np.float64) / 255.0 if "color" in v else np.ones((len(pos), 4))
                    corners = [[(*pos[k], *uv[k], *col[k]) for k in tri] for tri in tris]
                    parts.append(dict(names=names, chain=chain, tchain=tchain, tex=order_of(f.string(image[22]) if image is not None else None),
                                      blend=st.get("func", (4, 5)) if st.get("blend") else None,
                                      color=st.get("color", st.get("diffuse", (1.0, 1.0, 1.0, 1.0))), corners=corners))
        for child in scene.obj_list(f, f.ref(node[7])):
            walk(child, names, chain, tchain, texmat, image, st)

    walk(f.ref(f.of_type("igSceneInfo")[0][5]), [], [], [], False, None, {})
    return parts


def packed_textures(srcs, out):
    pack.OBJECTS = -1
    textures, order, ms, _ = pack.collect([(2, s) for s in srcs], None, (256, 256, 256))
    pack.write(out, textures, order, pack.split_by_chunk(ms, 0), 0)
    return order


def chain_matrix(chain, t):
    mm = np.eye(4)
    for s in chain:
        mm = mm @ s.local(t)  # (row vectors: the innermost first)
    return mm


def smoke_table(e):
    """clFactorySmokeManager::clFactorySmokeManager (0x8617e44): 16 plumes, each (its place's name in factory_smoke_position.igb, its
    yaw in degrees) at 8 bytes a row; the three variants (group name, scale) at 8 bytes a row; the two IGBs"""
    f = None
    for name in ("_ZN21clFactorySmokeManagerC2Ev", "_ZN21clFactorySmokeManagerC1Ev"):
        if name in e.sym:
            f = e.func(name)
            break
    if f is None:
        return None
    strs, tabs = [], []
    for i in f:
        for op in i.operands:
            v = op.imm if op.type == X.X86_OP_IMM else op.mem.disp if op.type == X.X86_OP_MEM else None
            if v is None or v < 0x9000000 or e.off(v) is None:
                continue
            s = e.cstr(v)
            if s and s.endswith(".igb"):
                strs.append(s) if s not in strs else None
            elif op.type == X.X86_OP_MEM and op.mem.scale == 8 or (op.type == X.X86_OP_MEM and op.mem.index != 0):
                tabs.append(v)
    pos_igb = next((s for s in strs if "position" in s), None)
    model = next((s for s in strs if "position" not in s), None)
    if not pos_igb or not model:
        return None
    rows, variants = [], []
    for base in sorted(set(tabs)):
        for b in (base, base - 4):  # (a table is read at its name's or its float's offset)
            s = e.cstr(e.u32(b)) if e.off(b) is not None and e.off(e.u32(b)) is not None else None
            if s and s.startswith("entotsu") and not variants:
                variants = [(e.cstr(e.u32(b + 8 * k)), e.f32(b + 8 * k + 4)) for k in range(3)]
            elif s and not s.startswith("entotsu") and not rows and not s.endswith(".igb"):
                k = 0
                while k < 64 and e.off(e.u32(b + 8 * k)) is not None and e.cstr(e.u32(b + 8 * k)):
                    rows.append((e.cstr(e.u32(b + 8 * k)), e.f32(b + 8 * k + 4)))
                    k += 1
    return dict(model=model, position=pos_igb, rows=rows[:16], variants=variants)


def _ctor(e, cls):
    for name in ("_ZN%d%sC2Ev" % (len(cls), cls), "_ZN%d%sC1Ev" % (len(cls), cls)):
        if name in e.sym:
            return e.func(name)
    return None


def _abs_refs(e, f):
    """every absolute address an instruction of f names (immediates and memory displacements past 0x9000000)"""
    out = []
    for i in f:
        for op in i.operands:
            v = op.imm if op.type == X.X86_OP_IMM else op.mem.disp if op.type == X.X86_OP_MEM else None
            if v is not None and v >= 0x9000000 and e.off(v) is not None and v not in out:
                out.append(v)
    return out


def _str_at(e, a):
    p = e.u32(a) if e.off(a) is not None else None
    return e.cstr(p) if p and e.off(p) is not None else None


def meteo_table(e):
    """clMeteoManager::clMeteoManager (0x86207d8): its IGB (a pointer to the name) and its six areas (name, frames), 8 bytes a row"""
    f = _ctor(e, "clMeteoManager")
    if f is None:
        return None
    path = names = None
    for v in _abs_refs(e, f):
        s = _str_at(e, v)
        if s and s.endswith(".igb"):
            path = s
        elif s and names is None and e.i32(v + 4) > 0:
            names = []
            while len(names) < 16 and _str_at(e, v + 8 * len(names)) and 0 < e.i32(v + 8 * len(names) + 4) < 10000:
                names.append((_str_at(e, v + 8 * len(names)), e.i32(v + 8 * len(names) + 4)))
    return dict(model=path, areas=names) if path and names else None


def billboard_table(e):
    """clDrillerBillboardManager::clDrillerBillboardManager (0x8622508): its IGB and the four signs it shows one of by distance"""
    f = _ctor(e, "clDrillerBillboardManager")
    if f is None:
        return None
    path = names = None
    for v in _abs_refs(e, f):
        s = e.cstr(v)
        if s and s.endswith(".igb"):
            path = s
        elif _str_at(e, v) and names is None and not _str_at(e, v).endswith(".igb"):
            names = [_str_at(e, v + 4 * k) for k in range(4)]
    return dict(model=path, signs=names) if path and names else None


def node_translation(path, name):
    f = IGB(path)
    for o in f.of_type("igTransform"):
        if o[2] is not None and f.string(o[2]) == name:
            return np.frombuffer(o[8].raw, "<f4").reshape(4, 4)[3, :3].astype(float).tolist()
    return None


# ---- the routes
def route_points(path, group, names):
    f = IGB(path)
    info = f.of_type("igSceneInfo")
    root = f.ref(info[0][5])
    found = [None]

    def name_of(n):
        try:
            return f.string(n[2])
        except Exception:
            return None

    def walk(n):
        if n is None or n.mem is not None or found[0] is not None:
            return
        if name_of(n) == group:
            found[0] = n
            return
        for c in scene.obj_list(f, f.ref(n[7])):
            walk(c)

    walk(root)
    if found[0] is None:
        return []
    kids = {}

    def collect(n):
        if n is None or n.mem is not None:
            return
        if n.type == "igTransform" and n[8] is not None and name_of(n) not in kids:
            kids[name_of(n)] = np.frombuffer(n[8].raw, dtype="<f4").reshape(4, 4)[3, :3].tolist()
        for c in scene.obj_list(f, f.ref(n[7])):
            collect(c)

    collect(found[0])
    return [kids[k] for k in names if k in kids]


def main():
    root, data_dir, header = sys.argv[1:4]
    e = Elf(os.path.join(root, "main"))
    trig = triggers(e)
    tmap = typemap(e, "_ZN17nsStageEffectData43TraceObjectTypeGetFromStageEffectObjectTypeENS_23emStageEffectObjectTypeE")
    mmap = typemap(e, "_ZN17nsStageEffectData42MiscObjectTypeGetFramStageEffectObjectTypeENS_23emStageEffectObjectTypeE")
    details = trace_details(e)
    models = kind_models(e)
    pnames = point_names(e)
    kd = kinds(e)
    fw = fireworks(e)
    # the rotations: each kind's array, instance * points + point (the details give the points)
    rot_words = {}
    lo = min(k["rot"] for k in kd.values())
    hi = max(k["rot"] for k in kd.values()) + 0x100
    rot_words = static_floats(e, lo, hi)
    fl = lambda a: struct.unpack("<f", struct.pack("<I", rot_words.get(a, 0)))[0]

    # the models: one pack each (data/stagefx/<name>.wpk), as the arcade's (clModelObject draws the IGB as it is)
    out_dir = os.path.join(data_dir, "stagefx")
    os.makedirs(out_dir, exist_ok=True)
    model_names = []
    for k in sorted(set(m for ms in models for m in ms if m)):
        model_names.append(os.path.splitext(os.path.basename(k))[0])
    train = train_models(e)  # (clTrain's, misc details 65 and 66: shown where it stands, in the IGB's own place)
    model_names += [t for t in train if t not in model_names]
    for name in model_names:
        src = os.path.join(root, "data", "effect", name + ".igb")
        dst = os.path.join(out_dir, name + ".wpk")
        if not os.path.exists(src):
            print("pack_stagefx: no", src, "(that object is left out)")
            continue
        if os.path.exists(dst) and os.path.getmtime(dst) >= os.path.getmtime(src):
            continue
        pack.OBJECTS = -1
        # group 2 (WPK_LONG, the far scenery's: groups 3 on are named objects, drawn only when asked for)
        textures, order, ms, _ = pack.collect([(2, src)], None, (256, 256, 256))
        pack.write(dst, textures, order, pack.split_by_chunk(ms, 0), 0)
    rows = []
    for d in details:
        k = kd.get(d["kind"])
        if k is None:
            continue
        n_inst = len(models[d["kind"]]) // 2
        group = e.cstr(e.u32(k["names"] + 4 * d["inst"]))
        pts = route_points(os.path.join(root, k["route"]), group, pnames[:d["points"]])
        if len(pts) < 2:
            print("pack_stagefx: detail %d (%s %s): no route" % (d["detail"], k["route"], group))
            continue
        rot = [[fl(k["rot"] + 12 * (d["inst"] * d["points"] + p) + 4 * j) for j in range(3)] for p in range(len(pts))]
        ms = models[d["kind"]]
        day = os.path.splitext(os.path.basename(ms[d["inst"]]))[0]
        night = os.path.splitext(os.path.basename(ms[d["inst"] + n_inst]))[0]
        rows.append(dict(d, group=group, pts=pts, rot=rot, model=(model_names.index(day), model_names.index(night))))
    fwm = firework_models(root, out_dir)
    fw = sorted(fw, key=lambda x: x["id"])
    lamps = oncomer_lamps(e, root)
    if lamps:  # (its model: data/stagefx/car_frontlight2.wpk)
        src = os.path.join(root, lamps["light"])
        pack.OBJECTS = -1
        textures, order, ms, _ = pack.collect([(0, src)], None, (256, 256, 256))
        pack.write(os.path.join(out_dir, os.path.splitext(os.path.basename(src))[0] + ".wpk"), textures, order, pack.split_by_chunk(ms, 0), 0)
    bt = bird_table(e)
    bm = bird_models(root, out_dir, bt["models"]) if bt else None
    brows = []
    if bt:
        for b in bt["birds"]:
            pts = route_points(os.path.join(root, bt["route"]), b["group"], bt["points"])
            if len(pts) != len(bt["points"]):
                print("pack_stagefx: bird %s: %d of %d route points" % (b["group"], len(pts), len(bt["points"])))
            brows.append(dict(b, pts=pts))
    # the factory smoke: each variant's triangles in the model's space, each part's texture offset at the loop's start and end
    sm = smoke_table(e)
    smoke = None
    if sm and os.path.exists(os.path.join(root, sm["model"])):
        src = os.path.join(root, sm["model"])
        order = packed_textures([src], os.path.join(out_dir, "smoke.wpk"))
        sparts = []
        for p in model_parts(src, lambda n: order.index(n) if n in order else 0):
            var = next((k for k, (vn, _) in enumerate(sm["variants"]) if vn in p["names"]), None)
            if var is None:
                continue
            m = chain_matrix(p["chain"], 0.0)
            ts = p["tchain"][0] if p["tchain"] else None
            off = [(0.0, 0.0), (0.0, 0.0)]
            dur = 1.0
            if ts is not None and ts.seq is not None and ts.seq[1] is not None:
                off = [tuple(ts.seq[1][0][:2]), tuple(ts.seq[1][-1][:2])]
                dur = ts.dur if ts.dur > 0 else float(ts.seq[0][-1])
            elif ts is not None:
                off = [tuple(ts.static[3, :2])] * 2
            corners = [[(*(np.array([c[0], c[1], c[2], 1.0]) @ m)[:3], *c[3:5], *[c[5 + j] * p["color"][j] for j in range(4)]) for c in tri] for tri in p["corners"]]
            sparts.append(dict(var=var, tex=p["tex"], corners=corners, off=off, dur=dur))
        places = [node_translation(os.path.join(root, sm["position"]), n) for n, _ in sm["rows"]]
        smoke = dict(sm, parts=sparts, places=places, n_tex=len(order))
    # the shooting stars: each plane's triangles, its parents' matrix, its own by frame (setAnimFrame(frame * 10 ms))
    mt = meteo_table(e)
    meteo = None
    if mt and os.path.exists(os.path.join(root, mt["model"])):
        src = os.path.join(root, mt["model"])
        order = packed_textures([src], os.path.join(out_dir, "meteo.wpk"))
        mparts = []
        frames = max(n for _, n in mt["areas"])
        for p in model_parts(src, lambda n: order.index(n) if n in order else 0):
            area = next((k for k, (an, _) in enumerate(mt["areas"]) if an in p["names"]), None)
            if area is None or not p["chain"]:
                continue
            own, parents = p["chain"][0], p["chain"][1:]
            pm = chain_matrix(parents, 0.0)
            mats = [own.local(fr * 0.01)[:, :3].reshape(-1) for fr in range(frames)]
            corners = [[(*c[:5], *[c[5 + j] * p["color"][j] for j in range(4)]) for c in tri] for tri in p["corners"]]
            mparts.append(dict(area=area, tex=p["tex"], corners=corners, parent=pm[:, :3].reshape(-1), mats=mats, blend=p["blend"]))
        meteo = dict(mt, parts=mparts, frames=frames, n_tex=len(order))
    # the Nagoya billboard: a model of its own (its signs named objects)
    bb = billboard_table(e)
    billboard = None
    if bb and os.path.exists(os.path.join(root, bb["model"])):
        src = os.path.join(root, bb["model"])
        order = packed_textures([src], os.path.join(out_dir, "billboard.wpk"))
        bparts_ = []
        for p in model_parts(src, lambda n: order.index(n) if n in order else 0):
            m = chain_matrix(p["chain"], 0.0)
            obj = next((n for n in p["names"] if n in bb["signs"] or n.endswith("rogo")), p["names"][-1])
            corners = [[(*(np.array([c[0], c[1], c[2], 1.0]) @ m)[:3], *c[3:9]) for c in tri] for tri in p["corners"]]
            bparts_.append(dict(obj=obj, tex=p["tex"], corners=corners))
        billboard = dict(bb, parts=bparts_, n_tex=len(order))
    # the cherry petals: clCherryblossumManager::init's IGB, the one geometry it hangs under every petal's transform
    cherry = None
    if "_ZN22clCherryblossumManager4initEfffffff" in e.sym:
        f_ = e.func("_ZN22clCherryblossumManager4initEfffffff")
        strs = [e.cstr(v) for v in _abs_refs(e, f_) if e.cstr(v)]
        model = next((s for s in strs if s.endswith(".igb")), None)
        shape = next((s for s in strs if s.endswith("Shape1")), None)
        if model and os.path.exists(os.path.join(root, model)):
            src = os.path.join(root, model)
            order = packed_textures([src], os.path.join(out_dir, "cherry.wpk"))
            ps = [p for p in model_parts(src, lambda n: order.index(n) if n in order else 0) if shape in p["names"]]
            if ps:
                cherry = dict(model=model, shape=shape, tex=ps[0]["tex"], blend=ps[0]["blend"], color=ps[0]["color"], corners=ps[0]["corners"])
    orvis = lua_numbers(os.path.join(root, "data", "orvis.lua"), "orvis")
    hakone = lua_numbers(os.path.join(root, "data", "orvis.lua"), "hakone")
    with open(header, "w", encoding="utf-8", newline="\n") as h:
        w = h.write
        w("/* Generated by tools/stage/pack_stagefx.py from the arcade's main and data/effect: do not edit. */\n")
        w("#ifndef STAGEFXDB_H\n#define STAGEFXDB_H\n\n")
        w("/* the triggers (nsStageEffectObject::StageObjectCheckAwakeStageEffect): area, from and to (m; no end: to < 0), day (0 morning, 1 night, 2\n"
          " * both), the trace detail it wakes (-1 none), the misc detail (-1 none) */\n")
        w("typedef struct { short area; float from, to; signed char day; signed char trace, misc; } stagefx_trigger;\n")
        w("#define STAGEFX_TRIGGERS %d\n" % len(trig))
        w("static const stagefx_trigger STAGEFX_TRIGGER[STAGEFX_TRIGGERS] = {\n")
        for t in trig:
            tr = tmap.get(t["type"], -1) if t["cat"] == 0 else -1
            mi = mmap.get(t["type"], -1) if t["cat"] == 1 else -1
            w("  { %d, %.1ff, %.1ff, %d, %d, %d },\n" % (t["area"], t["start"], t["end"] if t["has_end"] else -1.0, t["day"], tr, mi))
        w("};\n\n")
        w("/* the moving objects' models: data/stagefx/<name>.wpk */\n#define STAGEFX_MODELS %d\n" % len(model_names))
        w("static const char *const STAGEFX_MODEL[STAGEFX_MODELS] = {\n")
        for m in model_names:
            w("  \"%s\",\n" % m)
        w("};\n\n")
        w("/* each trace detail's object (clStageTraceObjectManager): its kind and instance, the route's points (the display's units) and their\n"
          " * rotations (degrees), the frames the route takes, the scale, the model by time of day (morning, night) */\n")
        w("#define STAGEFX_POINTS 11\n")
        w("typedef struct { signed char detail, kind, inst, points; int frames; float scale; short model[2]; float pos[STAGEFX_POINTS][3], rot[STAGEFX_POINTS][3]; const char *route; } stagefx_trace;\n")
        w("#define STAGEFX_TRACES %d\n" % len(rows))
        w("static const stagefx_trace STAGEFX_TRACE[STAGEFX_TRACES] = {\n")
        for r in rows:
            pos = ", ".join("{ %.2ff, %.2ff, %.2ff }" % tuple(p) for p in r["pts"])
            rot = ", ".join("{ %.3ff, %.3ff, %.3ff }" % tuple(p) for p in r["rot"])
            w("  { %d, %d, %d, %d, %d, %.3ff, { %d, %d }, { %s }, { %s }, \"%s\" },\n" % (r["detail"], r["kind"], r["inst"], len(r["pts"]), r["frames"], r["scale"],
                                                                                         r["model"][0], r["model"][1], pos, rot, r["group"]))
        w("};\n\n")
        w("/* the fireworks' places (clStageMiscObjectManager::awake, misc details 0..3, by detail) */\n")
        w("static const float STAGEFX_FIREWORK[4][3] = {\n")
        for f_ in fw:
            w("  { %.2ff, %.2ff, %.2ff }, /* detail %d */\n" % (*f_["pos"], f_["id"]))
        w("};\n\n")
        w("/* clTrain's model (morning, night): STAGEFX_MODEL's */\n")
        w("static const short STAGEFX_TRAIN_MODEL[2] = { %d, %d };\n\n" % tuple(model_names.index(t) for t in train))
        parts, n_tex = fwm if fwm else ([], 0)
        w("/* the fireworks' two models (clFireWorkManager: model 0 data/effect/%s.igb, the burst; 1 %s.igb, the trail), their quads: the\n"
          " * model, its colour group (the manager's colour nodes: the burst's fw00..fw03, the trail's fw01..fw07), the texture (data/stagefx/\n"
          " * fireworks.wpk's), the triangles' corners (x y z u v, in the part's own space); each part's matrix by frame (setAnimFrame(frame * 10 ms):\n"
          " * rows x, y, z and the translation, row vectors) */\n" % FW_FILES)
        w("#define STAGEFX_FW_TEXTURES %d\n#define STAGEFX_FW_PARTS %d\n" % (n_tex, len(parts)))
        w("#define STAGEFX_FW_FRAMES0 %d\n#define STAGEFX_FW_FRAMES1 %d\n" % FW_FRAMES)
        n_tris = sum(len(p["corners"]) for p in parts)
        w("typedef struct { unsigned char model, group, tex; unsigned short first, n; } stagefx_fwpart;\n")
        w("typedef struct { float v[3][5]; } stagefx_fwtri;\n")
        w("static const stagefx_fwpart STAGEFX_FWPART[%d] = {\n" % max(1, len(parts)))
        k = 0
        for p in parts:
            w("  { %d, %d, %d, %d, %d },\n" % (p["model"], p["group"], p["tex"], k, len(p["corners"])))
            k += len(p["corners"])
        w("};\n")
        w("static const stagefx_fwtri STAGEFX_FWTRI[%d] = {\n" % max(1, n_tris))
        for p in parts:
            for c in p["corners"]:
                w("  { { %s } },\n" % ", ".join("{ %s }" % ", ".join(cfl(x, 4) for x in v) for v in c))
        w("};\n")
        cf = lambda x: cfl(x, 5)
        for m in (0, 1):
            ps = [p for p in parts if p["model"] == m]
            w("static const float STAGEFX_FWMAT%d[%d][STAGEFX_FW_FRAMES%d][12] = {\n" % (m, max(1, len(ps)), m))
            for p in ps:
                w("  {\n")
                for mm in p["mats"]:
                    w("    { %s },\n" % ", ".join(cf(x) for x in mm))
                w("  },\n")
            w("};\n")
        w("\n/* the oncoming cars' headlights (nsCarDispManager::clOnComerCarManager): data/stagefx/%s.wpk at each traffic model's %s and %s (the\n"
          " * models' own places, in the car's space; by CAR_TRAFFIC_*: %s) */\n"
          % ((os.path.splitext(os.path.basename(lamps["light"]))[0],) + tuple(lamps["nulls"]) + (", ".join(lamps["bodies"]),) if lamps else ("none", "-", "-", "-")))
        w("#define STAGEFX_LAMP_MODEL \"%s\"\n" % (os.path.splitext(os.path.basename(lamps["light"]))[0] if lamps else ""))
        w("static const float STAGEFX_LAMP_AT[4][2][3] = {\n")
        for k in range(4):
            p = lamps["places"][k] if lamps else [(0, 0, 0), (0, 0, 0)]
            w("  { { %s }, { %s } },\n" % (", ".join(cfl(x, 6) for x in p[0]), ", ".join(cfl(x, 6) for x in p[1])))
        w("};\n")
        # the birds
        bparts, bn_tex = bm if bm else ([], 0)
        w("\n/* the birds (clBirdManager, misc details 32..64 = birds 0..32): each one's model (%s), scale and route (%s's group, its points\n"
          " * %s..: the display's units); the models' quads (data/stagefx/birds.wpk's textures; x y z u v) and each part's texture offset by\n"
          " * 60 Hz frame (its flipbook, looped) */\n" % (", ".join(bt["models"]) if bt else "-", bt["route"] if bt else "-", bt["points"][0] if bt else "-"))
        w("#define STAGEFX_BIRDS %d\n#define STAGEFX_BIRD_TEXTURES %d\n#define STAGEFX_BIRD_PARTS %d\n" % (len(brows), bn_tex, len(bparts)))
        w("typedef struct { unsigned char model, points; float scale; float pos[STAGEFX_POINTS][3]; const char *route; } stagefx_bird;\n")
        w("static const stagefx_bird STAGEFX_BIRD[%d] = {\n" % max(1, len(brows)))
        for r in brows:
            w("  { %d, %d, %s, { %s }, \"%s\" },\n" % (r["model"], len(r["pts"]), cfl(r["scale"], 4), ", ".join("{ %.2ff, %.2ff, %.2ff }" % tuple(p) for p in r["pts"]) or "{ 0 }", r["group"]))
        w("};\n")
        w("typedef struct { unsigned char model, tex; unsigned short first, n, frames, off; } stagefx_birdpart;\n")
        w("static const stagefx_birdpart STAGEFX_BIRDPART[%d] = {\n" % max(1, len(bparts)))
        k = o_ = 0
        for p in bparts:
            w("  { %d, %d, %d, %d, %d, %d },\n" % (p["model"], p["tex"], k, len(p["corners"]), len(p["offs"]), o_))
            k += len(p["corners"])
            o_ += len(p["offs"])
        w("};\n")
        w("static const stagefx_fwtri STAGEFX_BIRDTRI[%d] = {\n" % max(1, k))
        for p in bparts:
            for c in p["corners"]:
                w("  { { %s } },\n" % ", ".join("{ %s }" % ", ".join(cfl(x, 6) for x in v) for v in c))
        w("};\n")
        w("static const float STAGEFX_BIRDUV[%d][2] = {\n" % max(1, o_))
        for p in bparts:
            w("  %s\n" % " ".join("{ %s, %s }," % (cfl(u, 4), cfl(v, 4)) for u, v in p["offs"]))
        w("};\n")
        w("/* data/orvis.lua: the speeds (km/h) the speed cameras (orvis1..) and the Hakone birds (hakone1..: Time Attack's Hakone courses) wake at */\n")
        w("static const float STAGEFX_ORVIS_KMH[%d] = { %s };\n" % (max(1, len(orvis)), ", ".join(cfl(x, 6) for x in orvis) or "0"))
        w("static const float STAGEFX_HAKONE_KMH[%d] = { %s };\n" % (max(1, len(hakone)), ", ".join(cfl(x, 6) for x in hakone) or "0"))
        w("#define STAGEFX_ORVIS %d\n#define STAGEFX_HAKONE %d\n" % (len(orvis), len(hakone)))
        w("typedef struct { float v[3][9]; } stagefx_ctri; /* (x y z u v r g b a) */\n")
        # the smoke
        sp = smoke["parts"] if smoke else []
        w("\n/* the factory smoke (clFactorySmokeManager: %s, linked to view 2): each plume's place (%s's transforms, the translation alone) and\n"
          " * yaw (degrees), its variant (rand() %% 3 at the race's start) of these: group, scale; each part's triangles in the model's space, its\n"
          " * texture offset at the loop's start and end and the loop's length (s) */\n" % (smoke["model"] if smoke else "-", smoke["position"] if smoke else "-"))
        w("#define STAGEFX_SMOKES %d\n#define STAGEFX_SMOKE_PARTS %d\n#define STAGEFX_SMOKE_TEXTURES %d\n" % (len(smoke["rows"]) if smoke else 0, len(sp), smoke["n_tex"] if smoke else 0))
        w("static const struct { float pos[3], yaw; const char *name; } STAGEFX_SMOKE[%d] = {\n" % max(1, len(smoke["rows"]) if smoke else 1))
        for (n, yaw), p in zip(smoke["rows"] if smoke else [], smoke["places"] if smoke else []):
            p = p or [0.0, 0.0, 0.0]
            w("  { { %.2ff, %.2ff, %.2ff }, %s, \"%s\" },\n" % (p[0], p[1], p[2], cfl(yaw, 6), n))
        w("};\nstatic const float STAGEFX_SMOKE_SCALE[3] = { %s };\n" % ", ".join(cfl(s, 4) for _, s in (smoke["variants"] if smoke else [("", 1.0)] * 3)))
        w("typedef struct { unsigned char var, tex; unsigned short first, n; float off0[2], off1[2], dur; } stagefx_smokepart;\n")
        w("static const stagefx_smokepart STAGEFX_SMOKEPART[%d] = {\n" % max(1, len(sp)))
        k = 0
        for p in sp:
            w("  { %d, %d, %d, %d, { %s, %s }, { %s, %s }, %s },\n" % (p["var"], p["tex"], k, len(p["corners"]), cfl(p["off"][0][0], 4), cfl(p["off"][0][1], 4),
                                                                   cfl(p["off"][1][0], 4), cfl(p["off"][1][1], 4), cfl(p["dur"], 6)))
            k += len(p["corners"])
        w("};\nstatic const stagefx_ctri STAGEFX_SMOKETRI[%d] = {\n" % max(1, k))
        for p in sp:
            for c in p["corners"]:
                w("  { { %s } },\n" % ", ".join("{ %s }" % ", ".join(cfl(x, 5) for x in v) for v in c))
        w("};\n")
        # the shooting stars
        mp = meteo["parts"] if meteo else []
        w("\n/* the shooting stars (clMeteoManager: %s, linked to view 1; Time Attack's Hakone only): areas 0..5 (%s), each shown for its frames\n"
          " * at setAnimFrame(frame * 10 ms); each plane's triangles in its own space, its parents' matrix (rows x y z t) and its own by frame;\n"
          " * the blend (src, dst: Alchemy's, 4 SRC_ALPHA, 5 ONE_MINUS_SRC_ALPHA, 1 ONE) */\n" % (meteo["model"] if meteo else "-", ", ".join(a for a, _ in meteo["areas"]) if meteo else "-"))
        w("#define STAGEFX_METEO_AREAS %d\n#define STAGEFX_METEO_FRAMES %d\n#define STAGEFX_METEO_PARTS %d\n#define STAGEFX_METEO_TEXTURES %d\n"
          % (len(meteo["areas"]) if meteo else 0, meteo["frames"] if meteo else 1, len(mp), meteo["n_tex"] if meteo else 0))
        w("static const short STAGEFX_METEO_AREA_FRAMES[%d] = { %s };\n" % (max(1, len(meteo["areas"]) if meteo else 1), ", ".join(str(n) for _, n in meteo["areas"]) if meteo else "0"))
        w("typedef struct { unsigned char area, tex, src, dst; unsigned short first, n; float parent[12]; } stagefx_meteopart;\n")
        w("static const stagefx_meteopart STAGEFX_METEOPART[%d] = {\n" % max(1, len(mp)))
        k = 0
        for p in mp:
            b = p["blend"] or (4, 5)
            w("  { %d, %d, %d, %d, %d, %d, { %s } },\n" % (p["area"], p["tex"], b[0], b[1], k, len(p["corners"]), ", ".join(cfl(x, 7) for x in p["parent"])))
            k += len(p["corners"])
        w("};\nstatic const stagefx_ctri STAGEFX_METEOTRI[%d] = {\n" % max(1, k))
        for p in mp:
            for c in p["corners"]:
                w("  { { %s } },\n" % ", ".join("{ %s }" % ", ".join(cfl(x, 5) for x in v) for v in c))
        w("};\nstatic const float STAGEFX_METEOMAT[%d][STAGEFX_METEO_FRAMES][12] = {\n" % max(1, len(mp)))
        for p in mp:
            w("  {\n")
            for mm in p["mats"]:
                w("    { %s },\n" % ", ".join(cfl(x, 6) for x in mm))
            w("  },\n")
        w("};\n")
        # the cherry petals
        w("\n/* the cherry petals (clCherryblossumManager: %s's %s, hung under each petal's transform; data/stagefx/cherry.wpk's texture): its\n"
          " * triangles (x y z u v r g b a, its own space) and the blend (src, dst: Alchemy's; 0 0 off) */\n" % ((cherry["model"], cherry["shape"]) if cherry else ("-", "-")))
        ct = cherry["corners"] if cherry else []
        cb = (cherry["blend"] or (0, 0)) if cherry else (0, 0)
        w("#define STAGEFX_CHERRY_TRIS %d\n#define STAGEFX_CHERRY_SRC %d\n#define STAGEFX_CHERRY_DST %d\n" % (len(ct), cb[0], cb[1]))
        w("static const stagefx_ctri STAGEFX_CHERRYTRI[%d] = {\n" % max(1, len(ct)))
        for c in ct:
            w("  { { %s } },\n" % ", ".join("{ %s }" % ", ".join(cfl(x, 6) for x in v) for v in c))
        w("};\n")
        # the billboard
        w("\n/* the Nagoya billboard (clDrillerBillboardManager: %s, its textures data/stagefx/billboard.wpk; Nagoya only): its parts' triangles\n"
          " * in the world (the IGB's own places), each part's sign (0..3: the four one of which is shown by the player's distance, %s; -1\n"
          " * always shown) */\n" % ((billboard["model"], ", ".join(billboard["signs"])) if billboard else ("-", "-")))
        bp = billboard["parts"] if billboard else []
        w("#define STAGEFX_BB_PARTS %d\n#define STAGEFX_BB_TEXTURES %d\n" % (len(bp), billboard["n_tex"] if billboard else 0))
        w("typedef struct { signed char sign; unsigned char tex; unsigned short first, n; const char *name; } stagefx_bbpart;\n")
        w("static const stagefx_bbpart STAGEFX_BBPART[%d] = {\n" % max(1, len(bp)))
        k = 0
        for p in bp:
            sg = billboard["signs"].index(p["obj"]) if p["obj"] in billboard["signs"] else -1
            w("  { %d, %d, %d, %d, \"%s\" },\n" % (sg, p["tex"], k, len(p["corners"]), p["obj"]))
            k += len(p["corners"])
        w("};\nstatic const stagefx_ctri STAGEFX_BBTRI[%d] = {\n" % max(1, k))
        for p in bp:
            for c in p["corners"]:
                w("  { { %s } },\n" % ", ".join("{ %s }" % ", ".join(cfl(x, 6) for x in v) for v in c))
        w("};\n")
        w("\n#endif\n")
    print("stagefx: %d triggers, %d moving objects, %d models -> %s, %s" % (len(trig), len(rows), len(model_names), out_dir, header))


if __name__ == "__main__":
    main()
