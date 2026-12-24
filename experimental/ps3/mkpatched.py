#!/usr/bin/env python3
"""Make gen/: a big-endian-host copy of the physics runtime header and car.c (the repo's own files are not touched).
Guest memory stays little-endian bytes (phys.img loads as it is); the accessors swap on a big-endian host."""
import os, re, sys
R = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
G = os.path.join(os.path.dirname(os.path.abspath(__file__)), "gen")
os.makedirs(G, exist_ok=True)
for f in ("rc_runtime.c", "rc_addr.h", "rc_fn.h"):
    d = os.path.join(G, f)
    if os.path.lexists(d): os.remove(d)
    os.symlink(os.path.join(R, "src", "phys", f), d)
# phys_rc.c: SSE 16-byte memory operands and rep stosd stored raw; make them little-endian too
pc = open(os.path.join(R, "src/phys/phys_rc.c")).read()
n1 = len(re.findall(r"memcpy\(s_, VA\(([^;]*)\), 16\);", pc))
pc = re.sub(r"memcpy\(s_, VA\(([^;]*)\), 16\);", r"memcpy(s_, VA(\1), 16); for (int k_ = 0; k_ < 4; k_++) s_[k_] = __builtin_bswap32(s_[k_]);", pc)
n2 = len(re.findall(r"memcpy\(VA\((\w+)\), &v_, 4\);", pc))
pc = re.sub(r"memcpy\(VA\((\w+)\), &v_, 4\);", r"W32(\1, v_);", pc)
dst = os.path.join(G, "phys_rc.c")
if os.path.lexists(dst) and os.path.islink(dst): os.remove(dst)
if not os.path.exists(dst) or open(dst).read() != pc: open(dst, "w").write(pc)
print("phys_rc.c: %d SSE operands, %d rep stosd swapped" % (n1, n2))
h = open(os.path.join(R, "src/phys/rc_runtime.h")).read()
rep = {
 "RC_INLINE uint32_t M16(uint32_t a) {": "RC_INLINE uint32_t M16(uint32_t a) { uint16_t v; memcpy(&v, VA(a), 2); return __builtin_bswap16(v); }\nRC_INLINE uint32_t M16_OLD(uint32_t a) {",
 "RC_INLINE uint32_t M32(uint32_t a) {": "RC_INLINE uint32_t M32(uint32_t a) { uint32_t v; memcpy(&v, VA(a), 4); return __builtin_bswap32(v); }\nRC_INLINE uint32_t M32_OLD(uint32_t a) {",
 "RC_INLINE float MF(uint32_t a) {": "RC_INLINE float MF(uint32_t a) { uint32_t u = M32(a); float v; memcpy(&v, &u, 4); return v; }\nRC_INLINE float MF_OLD(uint32_t a) {",
 "RC_INLINE double MD(uint32_t a) {": "RC_INLINE double MD(uint32_t a) { uint64_t u; double v; memcpy(&u, VA(a), 8); u = __builtin_bswap64(u); memcpy(&v, &u, 8); return v; }\nRC_INLINE double MD_OLD(uint32_t a) {",
 "RC_INLINE void W16(uint32_t a, uint32_t v) {": "RC_INLINE void W16(uint32_t a, uint32_t v) { uint16_t x = __builtin_bswap16((uint16_t)v); memcpy(VA(a), &x, 2); }\nRC_INLINE void W16_OLD(uint32_t a, uint32_t v) {",
 "RC_INLINE void W32(uint32_t a, uint32_t v) {": "RC_INLINE void W32(uint32_t a, uint32_t v) { v = __builtin_bswap32(v); memcpy(VA(a), &v, 4); }\nRC_INLINE void W32_OLD(uint32_t a, uint32_t v) {",
 "RC_INLINE void WF(uint32_t a, float v) {": "RC_INLINE void WF(uint32_t a, float v) { uint32_t u; memcpy(&u, &v, 4); W32(a, u); }\nRC_INLINE void WF_OLD(uint32_t a, float v) {",
 "RC_INLINE void WD(uint32_t a, double v) {": "RC_INLINE void WD(uint32_t a, double v) { uint64_t u; memcpy(&u, &v, 8); u = __builtin_bswap64(u); memcpy(VA(a), &u, 8); }\nRC_INLINE void WD_OLD(uint32_t a, double v) {",
}
for k, v in rep.items():
    assert h.count(k) == 1, k
    h = h.replace(k, v)
# heap and stack no larger than they get (321 KB of heap at most): a physics block is 8.5 MB, not 12, and split-screen has one a player
a = '#define RC_MEM_SIZE (RC_STACK_TOP - RC_MEM_BASE)'
assert h.count(a) == 1
h = h.replace(a, "#undef RC_HEAP_SIZE\n#undef RC_STACK_SIZE\n#undef RC_STACK_TOP\n#define RC_HEAP_SIZE 0x100000u\n#define RC_STACK_SIZE 0x80000u\n#define RC_STACK_TOP (RC_HEAP_BASE + RC_HEAP_SIZE + RC_STACK_SIZE)\n" + a)
# word-swapping copy for float / int arrays moved between guest memory and C structs
h += """
static inline void le_memcpy(void *d, const void *s, size_t n) {
  const uint32_t *a = (const uint32_t *)s; uint32_t *b = (uint32_t *)d; /* (word-aligned float arrays only) */
  uint8_t t[4]; for (size_t i = 0; i + 4 <= n; i += 4) { memcpy(t, (const uint8_t *)s + i, 4); uint32_t w; memcpy(&w, t, 4); w = __builtin_bswap32(w); memcpy((uint8_t *)d + i, &w, 4); }
  (void)a; (void)b;
}
static inline void le_memcpy2(void *d, const void *s, size_t n) {
  for (size_t i = 0; i + 2 <= n; i += 2) { uint8_t a = ((const uint8_t *)s)[i], b = ((const uint8_t *)s)[i + 1]; ((uint8_t *)d)[i] = b, ((uint8_t *)d)[i + 1] = a; }
}
"""
open(os.path.join(G, "rc_runtime.h"), "w").write(h)
# where a physics block comes from: rsxgl.c has the graphics pool for split-screen's
p = os.path.join(G, "rc_runtime.c")
rc = open(p).read()
for old, new in (("calloc(1, RC_MEM_SIZE)", "rc_block(RC_MEM_SIZE)"), ("free(ctx->mem)", "rc_block_free(ctx->mem)")):
    assert rc.count(old) == 1, old
    rc = rc.replace(old, new)
rc = rc.replace('int rc_load_image(', '__attribute__((weak)) void *rc_block(size_t n) { return calloc(1, n); }\n__attribute__((weak)) void rc_block_free(void *p) { free(p); }\n\nint rc_load_image(', 1)
if os.path.islink(p): os.remove(p)
open(p, "w").write(rc)
cm = open(os.path.join(R, "src/cmapphys.c")).read()
assert "VA(" not in cm # (no raw copies to turn round)
open(os.path.join(G, "cmapphys.c"), "w").write(cm.replace('#include "phys/rc_runtime.h"', '#include "rc_runtime.h"'))
skip = ("title_log", "data", "CAR_LINK_PACKET")  # (blocks passed on in the guest's own bytes)
raw = re.compile(r"memcpy\(([^;]*?), ((?:packet|run|areas) \+ |run, |s \+ (?:OFF|0x))")  # (link packets and recorded runs: the guest's bytes in host memory)
half = ("0x210", "&type")  # (16-bit fields)
out = []
for ln in open(os.path.join(R, "src/car.c")).read().split("\n"):
    if "memcpy(" in ln and "VA(" in ln and not any(s in ln for s in skip):
        # (guest to guest stays as it is; one side the guest's: swapped; two such copies on a line: look at it)
        calls = re.findall(r"memcpy\((.*?), (.*?), [^,]*?\)[;,]", ln)
        assert len(calls) == 1, ln
        if not ("VA(" in calls[0][0] and "VA(" in calls[0][1]): ln = ln.replace("memcpy(", "le_memcpy2(" if "0x210" in ln else "le_memcpy(")
    elif raw.search(ln):
        ln = ";".join(", ".join(re.sub(r"(?<!le_)memcpy\(", "le_memcpy2(" if any(h in c for h in half) else "le_memcpy(", c) for c in re.split(r", (?=memcpy)", part)) for part in ln.split(";"))
    elif "memcpy(" in ln and ("VA(" in ln or "packet" in ln): print("  left as it is:", ln.strip()[:120])
    ln = ln.replace("const float *b = (const float *)VA(P.cam);", "float b[16]; le_memcpy(b, VA(P.cam), sizeof b);")
    out.append(ln)
c = "\n".join(out).replace('#include "phys/rc_runtime.h"', '#include "rc_runtime.h"')
open(os.path.join(G, "car.c"), "w").write(c)
print("gen/ ready; car.c memcpy sites swapped:", c.count("le_memcpy("))
