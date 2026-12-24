#!/usr/bin/env python3
"""The game's GLSL ES programs (tools/vkprogs/*.txt) to Cg, compiled for the PS3's RSX by rsx-cgc.

    glsl2cg.py <dumps dir> <out dir>     writes <key>.vcg/.fcg and .vpo/.fpo; prints each failure

Matrices: `uM * v` becomes mul(v, uM), so a GL column-major array goes up as it is (a row is a GL column)."""
import os, re, struct, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "tools"))
from vkglsl import key, read_dump  # noqa: E402

CGC = os.path.expanduser("~/ps3dev/bin/rsx-cgc")
SAMPLER = {"sampler2D": "sampler2D", "samplerCube": "samplerCUBE"}


def pre(src):
    r = subprocess.run(["gcc", "-E", "-P", "-undef", "-x", "c", "-"], input=src, capture_output=True, text=True)
    if r.returncode: raise SystemExit(r.stderr)
    return r.stdout


def close(s, i):
    """the index past the parenthesis that closes the one at s[i]"""
    d = 0
    for j in range(i, len(s)):
        d += (s[j] == "(") - (s[j] == ")")
        if not d: return j + 1
    raise ValueError("unbalanced")


def args(s):
    out, d, a = [], 0, 0
    for i, c in enumerate(s):
        d += (c == "(") - (c == ")")
        if c == "," and not d: out.append(s[a:i].strip()); a = i + 1
    return out + [s[a:].strip()]


def calls(s, name, fn):
    at = 0
    while True:
        m = re.compile(r"\b%s\s*\(" % name).search(s, at)
        if not m: return s
        e = close(s, m.end() - 1)
        r = fn(args(s[m.end():e - 1]))
        if r is None: at = m.end(); continue
        s = s[:m.start()] + r + s[e:]
        at = m.start() + 1


def decls(src, kind):
    found = []
    def take(m):
        found.extend((m.group(1), n.strip()) for n in m.group(2).split(","))
        return ""
    return re.sub(r"\b%s\s+(\w+)\s+([^;]+);" % kind, take, src), found


def cg(src, stage, attribs, varyings):
    src = re.sub(r"\b(lowp|mediump|highp)\b", "", pre(src))
    src = re.sub(r"\bprecision\s+\w+\s*;|invariant\s+gl_Position\s*;", "", src)
    src, at = decls(src, "attribute")
    src, va = decls(src, "varying")
    src, un = decls(src, "uniform")
    if stage == "v": varyings.extend(va)
    for t, m in un:  # M * vec4(...)
        if t != "mat4": continue
        while True:
            k = re.search(r"\b%s\s*\*\s*vec4\s*\(" % m, src)
            if not k: break
            e = close(src, k.end() - 1)
            src = src[:k.start()] + "mul(" + src[k.end() - 5 - (src[k.end() - 2] == " "):e] + ", %s)" % m + src[e:]
    src = calls(src, "texture2D", lambda a: "tex2D(%s, %s)" % tuple(a) if len(a) == 2 else "tex2Dbias(%s, vec4(%s, 0.0, %s))" % tuple(a))
    src = calls(src, "textureCube", lambda a: "texCUBE(%s, %s)" % tuple(a))
    for n in "234":
        scalar = lambda a, n=n: "vec%s(%s)" % (n, ", ".join([a[0]] * int(n))) if len(a) == 1 else None
        src = calls(src, "vec" + n, scalar)
    for a, b in (("mix", "lerp"), ("inversesqrt", "rsqrt"), ("fract", "frac"), ("mod", "fmod")): src = re.sub(r"\b%s\(" % a, b + "(", src)
    src = re.sub(r"\bvec([234])\b", r"float\1", src).replace("mat4", "float4x4")
    ty = lambda t: re.sub(r"^vec", "float", t).replace("mat4", "float4x4")
    head, par, units = [], [], 0
    for t, n in un:
        if t in SAMPLER: head.append("uniform %s %s : TEXUNIT%d;" % (SAMPLER[t], n, units)); units += 1
        else: head.append("uniform %s %s;" % (ty(t), n))
    names = [n for _, n in varyings]
    io = [(t, n) for t, n in varyings] if stage == "v" else va
    for t, n in io: head.append("static %s %s;" % (ty(t), n))
    pre_, post = [], []
    if stage == "v":
        for t, n in at:
            head.append("static %s %s;" % (ty(t), n))
            par.append("%s in_%s : ATTR%d" % (ty(t), n, attribs.index(n))); pre_.append("%s = in_%s;" % (n, n))
        head.append("static float4 gl_Position;")
        par.append("out float4 o_pos : POSITION"); post.append("o_pos = gl_Position;")
        for t, n in varyings: par.append("out %s o_%s : TEXCOORD%d" % (ty(t), n, names.index(n))); post.append("o_%s = %s;" % (n, n))
    else:
        for t, n in va: par.append("%s i_%s : TEXCOORD%d" % (ty(t), n, names.index(n))); pre_.append("%s = i_%s;" % (n, n))
        if "gl_FragCoord" in src:
            head.append("static float4 gl_FragCoord;"); par.append("float4 i_wpos : WPOS"); pre_.append("gl_FragCoord = i_wpos;")
        head.append("static float4 gl_FragColor;"); par.append("out float4 o_col : COLOR"); post.append("o_col = gl_FragColor;")
    src = re.sub(r"\bvoid\s+main\s*\(\s*\)", "void game_main()", src)
    return "\n".join(head) + "\n" + src.strip() + "\nvoid main(%s) {\n  %s\n  game_main();\n  %s\n}\n" % (", ".join(par), " ".join(pre_), " ".join(post))


def one(path, out):
    vs, fs, attribs = read_dump(path)
    k = "%016x" % key(vs, fs, attribs)
    var, err = [], []
    for stage, src in (("v", vs), ("f", fs)):
        f = os.path.join(out, k + "." + stage + "cg")
        open(f, "w").write(cg(src, stage, attribs, var))
        r = subprocess.run([CGC, "-quiet", "-profile", "rsx_%sp" % stage, "-bin", "-o", f[:-3] + stage + "po", f], capture_output=True, text=True, timeout=20)
        if r.returncode: err.append("%s.%scg: %s" % (k, stage, [l.split(": ", 1)[-1] for l in (r.stdout + r.stderr).split("\n") if "error" in l][:2]))
    return k, err


def pack(keys, out):
    """shaders.bin (rsxgl.c be_program): u32 count, 12 bytes of nothing, { u64 key, u32 vp, u32 fp }..., the files"""
    at, head, body = 16 + 16 * len(keys), struct.pack(">I12x", len(keys)), b""
    for k in keys:
        offs = []
        for ext in ("vpo", "fpo"):
            d = open(os.path.join(out, "%s.%s" % (k, ext)), "rb").read()
            offs.append(at + len(body))
            body += d + bytes(-len(d) % 16)
        head += struct.pack(">QII", int(k, 16), *offs)
    open(os.path.join(out, "shaders.bin"), "wb").write(head + body)


def main():
    src, out = sys.argv[1:3]
    os.makedirs(out, exist_ok=True)
    ps = sorted(os.path.join(src, f) for f in os.listdir(src) if f.endswith(".txt"))
    with ThreadPoolExecutor(os.cpu_count()) as ex: res = list(ex.map(lambda p: one(p, out), ps))
    bad = [e for _, es in res for e in es]
    print("%d programs, %d of %d shaders failed" % (len(res), len(bad), 2 * len(res)))
    print("\n".join(bad[:20]))
    if not bad: pack([k for k, _ in res], out)
    return bool(bad)


if __name__ == "__main__": sys.exit(main())
