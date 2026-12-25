#!/usr/bin/env python3
"""rcfast.py IN.c OUT.c: the arcade's recompiled physics (phys_rc.c) in a form the PSP's compiler makes short code of. Same results, bit by bit
(psp/rctest.sh). Every line of the input is one of a few dozen forms; one that is not known stops the build.
 - a place in memory: the arcade's stack and constant places without a check, the others with one check a pointer (rcfast.h)
 - the xmm registers: four floats each, not a union in memory
 - around calls: only the xmm lanes the called function may read are handed over, only those it may write and the caller still needs come back"""
import re, sys

src = open(sys.argv[1]).read()
K = r'0x[0-9a-f]+u?|\d+u?'
GPR = r'e(?:[a-d]x|[sd]i|bp|sp)'
lines = src.split('\n')
XN = 8
def lane(n, k): return 1 << (4 * n + k)
ALL = (1 << 32) - 1

# ---- memory ----
def close(s, i):  # the place after the bracket that closes the one before i
    d = 1
    while d:
        c = s[i]; d += c == '('; d -= c == ')'; i += 1
    return i
def strip(a):
    a = a.strip()
    while True:
        m = re.match(r'\(uint32_t\)\(', a)
        if m and close(a, m.end()) == len(a): a = a[m.end():-1].strip(); continue
        if a.startswith('(') and close(a, 1) == len(a): a = a[1:-1].strip(); continue
        return a
def place(a, frame):
    """the address as (kind, base, offset)"""
    a = strip(a)
    if re.fullmatch(K, a): return 'C', '0', int(a.rstrip('u'), 0)
    m = re.fullmatch(r'(.*?)\s*([+-])\s*(%s)' % K, a)
    b, o = (m[1].strip(), int(m[3].rstrip('u'), 0) * (1 if m[2] == '+' else -1)) if m else (a, 0)
    if o >= 1 << 31: o -= 1 << 32
    if not re.fullmatch(r'[\w\s+*()]*', b): return None
    if b == 'esp' or (b == 'ebp' and frame): return 'S', b, o
    if abs(o) >= 0x8000: return 'G', a, 0  # (a table's place and an index: looked at whole)
    return 'G', b, o
OPS = {'M8', 'M16', 'M32', 'MF', 'W8', 'W16', 'W32', 'WF'}
def memory(s, frame):
    out, i = '', 0
    for m in iter(lambda: re.compile(r'\b(M8|M16|M32|MF|W8|W16|W32|WF)\(').search(s, i), None):
        op, j, d = m[1], m.end(), 0
        while not (d == 0 and s[j] in ',)'):
            d += s[j] == '('; d -= s[j] == ')'; j += 1
        p = place(s[m.end():j], frame)
        out += s[i:m.start()]
        if p: out += f'{op}{p[0]}({p[1]}, {p[2]}'
        else: out += f'{op}({s[m.end():j]}'
        i = j
    return out + s[i:]
def args(s):  # (cdecl arguments of the imports)
    return re.sub(r'\bA(32|F)\((\d+)\)', lambda m: ('M32' if m[1] == '32' else 'MF') + f'S(esp, {4 * int(m[2])})', s)

# ---- flags ----
CMPSS = 'if (a_ != a_ || b_ != b_) { ZF = PF = CF = 1; } else { ZF = a_ == b_; CF = a_ < b_; PF = 0; } OF = SF = 0;'
def flags(s):
    s = s.replace(CMPSS, 'CF = !(a_ >= b_); ZF = !(a_ < b_) && !(a_ > b_); PF = __builtin_isunordered(a_, b_); OF = SF = 0;')
    if 'uint64_t w_ = (uint64_t)a_ - b_;' in s and 'CF = (w_ >> 63) & 1;' in s:
        s = s.replace('uint64_t w_ = (uint64_t)a_ - b_;', '').replace('(uint32_t)w_', '(a_ - b_)').replace('CF = (w_ >> 63) & 1;', 'CF = a_ < b_;')
        s = s.replace('OF = (((a_ ^ b_) & (a_ ^ r_)) >> 31) & 1;', 'OF = SF ^ ((int32_t)a_ < (int32_t)b_);')
    elif 'uint64_t w_ = (uint64_t)a_ + b_;' in s and 'CF = (w_ >> 32) & 1;' in s:
        s = s.replace('uint64_t w_ = (uint64_t)a_ + b_;', '').replace('(uint32_t)w_', '(a_ + b_)').replace('CF = (w_ >> 32) & 1;', 'CF = r_ < a_;')
    assert not (re.search(r'\bw_\b', s) and 'uint64_t w_' not in s), s
    return s

# ---- one line as something to look at and something to print ----
class Line: __slots__ = ('text', 'kind', 'use', 'df', 'succ', 'callee', 'lab', 'gprs', 'back', 'tail', 'pre', 'post', 'moves', 'pure')
SAVE = re.compile(r'(?:rc_cpu\.(?:e\w\w) = e\w\w; )*(?:rc_cpu\.X\[\d\] = X\d; )*')
def parse(raw, frame, name):
    o = Line()
    s = re.sub(r'/\*.*?\*/', '', raw).strip()
    s = re.sub(r'^RC_T\(0x[0-9a-f]+u?\);\s*', '', s)
    if 'rc_hook(' in s: s = re.sub(r'rc_cpu\.X\[\d\] = X\d; ', '', s) # (the port's side never looks at them)
    o.kind, o.use, o.df, o.succ, o.callee, o.lab, o.tail, o.pure, o.moves = 'op', 0, 0, [], None, None, 0, 0, None
    m = re.fullmatch(r'(L_\w+):;', s)
    if m: o.kind, o.lab, o.text = 'label', m[1], s; return o
    if s.startswith('if (!rc_record) {'): o.kind, o.text = 'maybe', re.sub(r'rc_cpu\.X\[\d\] = X\d; ', '', s); return o # (a function's first line: back at once)
    # calls and returns
    call = re.search(r'\b(f_[0-9a-f]+\(\)|rc_dispatch\(\w+\));', s)
    if call:
        o.kind, o.callee = 'call', call[1].split('(')[0]
        head, rest = s[:call.start()], s[call.end():]
        h = re.search(r'((?:rc_cpu\.(?:e\w\w|X\[\d\]) = (?:e\w\w|X\d); )*)$', head)
        o.gprs = ''.join(re.findall(r'rc_cpu\.e\w\w = e\w\w; ', h[1]))
        o.pre = memory(flags(args(head[:h.start()])), frame)
        assert 'X' not in o.pre.replace('XX', ''), raw
        o.text = call[1] + ';'
        r = re.fullmatch(r'\s*((?:(?:e\w\w|X\d) = rc_cpu\.(?:e\w\w|X\[\d\]); ?)*)(return;)?\s*(\}?)', rest)
        assert r, raw
        o.back, o.tail, o.post = ''.join(re.findall(r'e\w\w = rc_cpu\.e\w\w; ?', r[1])), bool(r[2]), r[3]
        return o
    m = re.search(r'((?:rc_cpu\.(?:e\w\w|X\[\d\]) = (?:e\w\w|X\d); )*)return;$', s)
    if m:
        o.kind = 'ret'; o.pre = memory(flags(args(s[:m.start()])), frame); o.gprs = ''.join(re.findall(r'rc_cpu\.e\w\w = e\w\w; ', m[1]))
        assert 'X' not in o.pre and 'return' not in o.pre, raw
        return o
    assert 'rc_cpu' not in s or 'rc_hook(' in s, raw
    assert 'return' not in s, raw
    for g in re.findall(r'goto (L_\w+);', s): o.succ.append(g)
    o.kind = 'goto' if re.fullmatch(r'goto L_\w+;', s) else 'switch' if s.startswith('switch') else 'op'
    # the xmm registers
    m = re.fullmatch(r'(X\d) = (X\d);', s)
    if m: a, b = int(m[1][1]), int(m[2][1]); o.moves = (a, [b]); o.text = ' '.join(f'X{a}_{k} = X{b}_{k};' for k in range(4)); return o
    m = re.fullmatch(r'\{ for \(int i_ = 0; i_ < 4; i_\+\+\) (X\d)\.u\[i_\] = (.*); \}', s)
    n = re.fullmatch(r'\{ uint32_t s_\[4\]; memcpy\(s_, VA\((.*)\), 16\); for \(int i_ = 0; i_ < 4; i_\+\+\) (X\d)\.u\[i_\] = (.*); \}', s)
    if m or n:
        d, e = (int(m[1][1]), m[2]) if m else (int(n[2][1]), n[3])
        z = re.fullmatch(r'(X\d)\.u\[i_\] \^ (X\d)\.u\[i_\]', e)
        o.pure = 1
        if z and z[1] == z[2]: o.text = ' '.join(f'X{d}_{k} = 0;' for k in range(4))
        else:
            regs = sorted({int(x[1]) for x in re.findall(r'X\d', e)})
            t = ''
            if n: p = place(n[1], frame); assert p and p[0] == 'C', raw; t = ''
            for k in range(4):
                x = re.sub(r'X(\d)\.u\[i_\]', lambda q: f'f2u(X{q[1]}_{k})', e)
                if n: x = x.replace('s_[i_]', f'M32C(0, {p[2] + 4 * k})')
                t += f'const uint32_t t{k}_ = {x}; '
            o.text = '{ ' + t + ' '.join(f'X{d}_{k} = u2f(t{k}_);' for k in range(4)) + ' }'
            o.moves = (d, regs)
        if o.moves is None: o.df = 15 << 4 * d
        return o
    # lane by lane, statement by statement
    t = s
    def stmt(q):
        e = q[4]
        o_rhs.append(e)
        return ''
    body = s
    for m in re.finditer(r'X(\d)\.[uf]\[(\d)\]', body):
        after = body[m.end():m.end() + 3]
        if after.startswith(' = ') and body[m.end():m.end() + 4] != ' == ': 
            if 'if (' not in body[:m.start()]: o.df |= lane(int(m[1]), int(m[2]))
            else: o.use |= 0  # (kept: a write that may not happen)
        else: o.use |= lane(int(m[1]), int(m[2]))
    # (a statement that reads a lane this same line has written before is counted as a use of the old value: too careful, never wrong)
    s = re.sub(r'(X\d)\.u\[1\] = \1\.u\[2\] = \1\.u\[3\] = 0;', lambda q: f'{q[1]}_1 = {q[1]}_2 = {q[1]}_3 = 0;', s)
    s = re.sub(r'X(\d)\.u\[(\d)\] = M32\(((?:[^;])*)\);', lambda q: f'X{q[1]}_{q[2]} = MF({q[3]});', s)
    s = re.sub(r'W32\(((?:[^;])*), X(\d)\.u\[(\d)\]\);', lambda q: f'WF({q[1]}, X{q[2]}_{q[3]});', s)
    s = re.sub(r'X(\d)\.u\[(\d)\] = ([^;=]*(?:[<>!=]=[^;=]*)*);', lambda q: f'X{q[1]}_{q[2]} = u2f({q[3]});', s)
    s = re.sub(r'X(\d)\.f\[(\d)\]', r'X\1_\2', s)
    s = re.sub(r'X(\d)\.u\[(\d)\](?! = )', r'f2u(X\1_\2)', s)
    assert not re.search(r'X\d\.|X\d\b(?!_)', s), raw + '\n' + s
    o.pure = bool(re.fullmatch(r'(X\d_\d = [^;]*; ?)+(X\d_1 = X\d_2 = X\d_3 = 0;)?', s))
    o.text = memory(flags(args(s)), frame)
    return o

# ---- the functions ----
class Func: pass
funcs, out, i = {}, [], 0
order = []
while i < len(lines):
    m = re.fullmatch(r'void (f_[0-9a-f]+)\(void\) \{', lines[i])
    if not m: order.append(lines[i]); i += 1; continue
    f = Func(); f.name = m[1]; j = i + 1
    if '(stub) */' in lines[i - 1]: # (the port's own few lines in its place: as they are)
        while lines[j] != '}': assert not re.search(r'\bf_|X\d|rc_dispatch', lines[j]), lines[j]; j += 1
        f.live_in = f.mod = f.live_out = 0; f.frame = 0; funcs[f.name] = f; order += lines[i:j + 1]; i = j + 1; continue
    f.head = []
    while re.match(r'\s*(RC_ENTRY|RC_FLAGS|uint32_t e|xmm_t X)', lines[j]):
        if 'xmm_t' not in lines[j]: f.head.append(lines[j].strip())
        j += 1
    e = j
    while lines[e] != '}': e += 1
    body = lines[j:e]
    # ebp is the frame's if it is only ever set from esp, or popped
    sets = [l for l in body if re.search(r'(?<![.\w])ebp = (?!ebp;)', re.sub(r'rc_cpu\.ebp = ebp;', '', l))]
    first = [k for k, l in enumerate(body) if re.search(r'; ebp = \(uint32_t\)\(esp\);', l)]
    used = [k for k, l in enumerate(body) if re.search(r'\(ebp [+-]|\(ebp\)', l) and not re.search(r'esp = \(uint32_t\)\(ebp\)|ebp = \(uint32_t\)\(esp\)', l)]
    f.frame = len(first) == 1 and (not used or used[0] > first[0]) and all(
        re.search(r'; ebp = \(uint32_t\)\(esp\);|ebp = (\(uint32_t\)\()?M32\(esp\)\)?; esp \+= 4;|esp = ebp; ebp = M32\(esp\)|M32\(esp\); esp \+= 4; ebp = \(uint32_t\)\(v_\); \}', l) for l in sets)
    f.odd = [l for l in sets if not f.frame][:2]
    f.lines = [parse(l, f.frame, f.name) for l in body if l.strip()]
    f.live_in = f.mod = f.live_out = 0
    funcs[f.name] = f; order.append(f)
    i = e + 1
for f in order:
    if not isinstance(f, str) and not (f.lines[-1].kind in ('ret', 'goto', 'switch') or f.lines[-1].tail): print('ends', f.name, f.lines[-1].text, file=sys.stderr)
text = '\n'.join(l for l in order if isinstance(l, str))
table = sorted(set(re.findall(r'case 0x[0-9a-f]+u: (f_[0-9a-f]+)\(\);', text)))
D = Func(); D.live_in = D.mod = D.live_out = 0; funcs['rc_dispatch'] = D

# ---- what each call hands over and takes back ----
for f in order:
    if isinstance(f, str): continue
    lab = {l.lab: k for k, l in enumerate(f.lines) if l.kind == 'label'}
    f.next = []
    for k, l in enumerate(f.lines):
        n = [lab[g] for g in l.succ]
        if l.kind not in ('ret', 'goto') and not l.tail and k + 1 < len(f.lines): n.append(k + 1)
        f.next.append(n)
    f.live = [0] * (len(f.lines) + 1)
real = [f for f in order if not isinstance(f, str)]
turn, again = 0, True
while again: # (what may be written)
    again = False
    for f in real:
        m = f.mod
        for l in f.lines:
            if l.kind == 'call': m |= funcs[l.callee].mod
            elif l.moves: m |= 15 << 4 * l.moves[0]
            else: m |= l.df | (sum(1 << b for b in range(32) if re.search(r'X%d_%d = ' % (b >> 2, b & 3), l.text)) if l.kind == 'op' and 'X' in l.text else 0)
        if m != f.mod: f.mod, again = m, True
    d = 0
    for t in table: d |= funcs[t].mod
    if d != D.mod: D.mod, again = d, True
def before(f, l, live):
    if l.kind == 'ret': return f.live_out
    if l.kind == 'maybe': return live | f.live_out
    if l.kind == 'call':
        c = funcs[l.callee]
        if l.tail: live = f.live_out
        return (live & ~c.mod) | c.live_in
    if l.moves:
        a, regs = l.moves; got = live >> 4 * a & 15; live &= ~(15 << 4 * a)
        for b in regs: live |= got << 4 * b
        return live
    if l.pure and not live & l.df: return live
    return (live & ~l.df) | l.use
again = True
while again:
    again = False; turn += 1
    for f in real:
        ch = True
        while ch:
            ch = False
            for k in range(len(f.lines) - 1, -1, -1):
                a = 0
                for n in f.next[k]: a |= f.live[n]
                v = before(f, f.lines[k], a) | f.live[k]
                if v != f.live[k]: f.live[k], ch = v, True
        v = f.live[0] if f.lines else 0
        if v != f.live_in: f.live_in, again = v, True
        for k, l in enumerate(f.lines):
            if l.kind != 'call': continue
            a = f.live_out if l.tail else 0
            for n in f.next[k]: a |= f.live[n]
            c = funcs[l.callee]
            if (a & c.mod) | c.live_out != c.live_out: c.live_out |= a & c.mod; again = True
    v = 0
    for t in table: v |= funcs[t].live_in
    if v != D.live_in: D.live_in, again = v, True
    for t in table:
        if D.live_out | funcs[t].live_out != funcs[t].live_out: funcs[t].live_out |= D.live_out; again = True

# ---- out ----
def give(m): return ''.join(f'rc_cpu.X[{b >> 2}].f[{b & 3}] = X{b >> 2}_{b & 3}; ' for b in range(32) if m >> b & 1)
def take(m): return ''.join(f'X{b >> 2}_{b & 3} = rc_cpu.X[{b >> 2}].f[{b & 3}]; ' for b in range(32) if m >> b & 1)
W, handed, calls = [], 0, 0
for f in order:
    if isinstance(f, str): W.append('#include "rc_runtime.h"\n#include "rcfast.h"' if f == '#include "rc_runtime.h"' else f); continue
    W.append(f'void {f.name}(void) {{')
    W += f.head + ['RC_HERE']
    mine = 0
    for l in f.lines:
        mine |= l.df | l.use | sum(1 << b for b in range(32) if f'X{b >> 2}_{b & 3}' in (getattr(l, 'text', '') if l.kind != 'ret' else ''))
    for k, l in enumerate(f.lines):
        if l.kind == 'call':
            a = f.live_out if l.tail else 0
            for n in f.next[k]: a |= f.live[n]
            c = funcs[l.callee]
            mine |= c.live_in | (a & c.mod) | ((a & ~c.mod) if l.tail else 0)
        elif l.kind == 'ret': mine |= f.live_out & f.mod
    if mine: W.append('float ' + ', '.join(f'X{b >> 2}_{b & 3}' + (f' = rc_cpu.X[{b >> 2}].f[{b & 3}]' if f.live_in >> b & 1 else ' = 0') for b in range(32) if mine >> b & 1) + ';')
    for k, l in enumerate(f.lines):
        if l.kind == 'call':
            a = f.live_out if l.tail else 0
            for n in f.next[k]: a |= f.live[n]
            c = funcs[l.callee]; calls += 1
            g = c.live_in | ((a & ~c.mod) if l.tail else 0); handed += bin(g).count('1')
            W.append(l.pre + l.gprs + give(g) + l.text + ' ' + (take(a & c.mod) + l.back if not l.tail else 'return;') + l.post)
        elif l.kind == 'ret': W.append(l.pre + l.gprs + give(f.live_out & f.mod) + 'return;')
        else: W.append(l.text)
    W.append('}')
open(sys.argv[2], 'w').write('\n'.join(W))
fr = sum(f.frame for f in real)
print(f'rcfast: {len(real)} functions ({fr} with a frame), {calls} calls hand over {handed} lanes; a call by pointer {bin(D.live_in).count("1")} in, {bin(D.live_out).count("1")} back; {turn} turns', file=sys.stderr)
if '-v' in sys.argv:
    for f in real:
        if f.odd and any('(ebp + ' in str(getattr(l, 'text', '')) for l in f.lines): print(f.name, f.odd)
