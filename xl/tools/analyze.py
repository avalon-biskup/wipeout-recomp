"""PE loading and code discovery for 32-bit x86 executables without relocations."""
import struct, bisect
from capstone import Cs, CS_ARCH_X86, CS_MODE_32
from capstone.x86 import *

class PE:
    def __init__(s, path, exact=False):
        d = s.raw = open(path, 'rb').read()
        u = lambda f, o: struct.unpack_from('<' + f, d, o)
        pe = u('I', 0x3c)[0]
        assert d[pe:pe+4] == b'PE\0\0' and u('H', pe+4)[0] == 0x14c, 'not a PE32 x86 file'
        n, opt = u('H', pe+6)[0], pe+24
        s.entry, s.base = u('I', opt+16)[0], u('I', opt+28)[0]
        s.size = u('I', opt+56)[0]
        s.entry += s.base
        s.img = bytearray(s.size)
        s.sections = []
        for i in range(n):
            b = opt + u('H', pe+20)[0] + 40*i
            vs, va, rs, rp = u('4I', b+8)
            if rp: s.img[va:va+min(rs, s.size-va)] = d[rp:rp+min(rs, s.size-va)]
            s.sections.append((d[b:b+8].rstrip(b'\0').decode(), s.base+va, max(vs, rs), u('I', b+36)[0]))
        _, s.tstart, ts, _ = next(x for x in s.sections if x[3] & 0x20)          # the code
        s.tend = s.tstart + ts
        s.imports = {}                      # IAT address -> (dll, name)
        q = u('I', opt+104)[0]
        st = lambda r: bytes(s.img[r:s.img.index(0, r)]).decode('latin1')
        while True:
            oft, _, _, nm, ft = struct.unpack_from('<5I', s.img, q)
            if not nm: break
            k = 0
            while True:
                v = struct.unpack_from('<I', s.img, (oft or ft)+k)[0]
                if not v: break
                s.imports[s.base+ft+k] = (st(nm).lower(), f'#{v&0xffff}' if v >> 31 else st(v+2))
                k += 4
            q += 20
        s.relocs = set()                    # where the file holds addresses, from its own table; empty: found by looking
        q, end = u('II', opt+136); end += q
        while exact and q and q < end:
            page, n = struct.unpack_from('<II', s.img, q)
            if n < 8: break
            s.relocs |= {s.base+page+(v & 0xfff) for v in struct.unpack_from(f'<{(n-8)//2}H', s.img, q+8) if v >> 12 == 3}
            q += n
    def u32(s, a): return struct.unpack_from('<I', s.img, a-s.base)[0]
    def in_text(s, a): return s.tstart <= a < s.tend

JCC = {'jo','jno','jb','jae','je','jne','jbe','ja','js','jns','jp','jnp','jl','jge','jle','jg',
       'jecxz','jcxz','loop','loope','loopne'}

class Func:
    def __init__(s, a): s.addr = a; s.insns = {}; s.leaders = {a}; s.tables = {}; s.bad = None; s.calls = set()

class Analyzer:
    def __init__(s, pe, extra=()):
        s.pe = pe; s.md = Cs(CS_ARCH_X86, CS_MODE_32); s.md.detail = True
        s.cache = {}; s.entries = {pe.entry: 'entry'}; s.funcs = {}; s.tablemem = {}
        s.warn = []
        for e in extra: s.entries[e] = 'extra'
    def dis(s, a):
        if a not in s.cache:
            o = a-s.pe.base
            s.cache[a] = next(s.md.disasm(bytes(s.pe.img[o:o+16]), a, 1), None) if s.pe.in_text(a) else None
        return s.cache[a]
    def jump_table(s, f, ins, hist):
        """Return the address list of `jmp [reg*4+table]`, bounded by the guarding cmp where possible."""
        m = ins.operands[0].mem
        t = m.disp & 0xffffffff
        if not s.pe.in_text(t): return None
        if s.pe.relocs:
            a = t
            while a in s.pe.relocs and s.pe.in_text(s.pe.u32(a)): a += 4
            s.tablemem[t] = a-t; return sorted({s.pe.u32(x) for x in range(t, a, 4)})
        idx, bound = m.index, None
        want = ins.reg_name(idx)
        full = {'e'+x+'x': x for x in 'abcd'}
        alias = lambda r: {r, full.get(r, '?')+'l', full.get(r, '?')+'x'} 
        bytetab = None
        for p in reversed(hist[-14:]):
            ops = p.operands
            if p.mnemonic in ('mov','movzx') and ops[0].type == X86_OP_REG and p.reg_name(ops[0].reg) in alias(want) \
               and ops[1].type == X86_OP_MEM and s.pe.in_text(ops[1].mem.disp & 0xffffffff) and ops[1].size == 1:
                bytetab = ops[1].mem.disp & 0xffffffff
                want = p.reg_name(ops[1].mem.base or ops[1].mem.index)
            elif p.mnemonic == 'cmp' and ops[0].type == X86_OP_REG and ops[1].type == X86_OP_IMM \
                 and p.reg_name(ops[0].reg) in alias(want):
                bound = ops[1].imm + 1; break
            elif p.mnemonic == 'and' and ops[0].type == X86_OP_REG and ops[1].type == X86_OP_IMM \
                 and p.reg_name(ops[0].reg) in alias(want) and not bytetab:
                bound = ops[1].imm + 1; break
        if bytetab and bound:
            o = bytetab-s.pe.base; b = s.pe.img[o:o+bound]
            s.tablemem[bytetab] = bound
            bound = max(b)+1
        res, a = [], t
        first = 0
        # memcpy-style negative/offset tables: entry 0 may be missing (points into code before table)
        while len(res) < (bound or 1024):
            v = s.pe.u32(a)
            if not s.pe.in_text(v) or (bound is None and (a in s.tablemem and a != t)): 
                if bound is None: break
                res.append(None)
            else: res.append(v)
            a += 4
        if not any(res):
            res, bound = [], len(res)
            # memcpy idiom: index runs from 1, or from -n to -1, so slot 0 is not an entry
            for step in (4, -4):
                a = t+step
                while abs(a-t) <= 32 and s.pe.in_text(v := s.pe.u32(a)): res.append(v); a += step
                if res: break
        s.tablemem[t] = len(res)*4
        if bound is None: s.warn.append(f'{ins.address:x}: unbounded table {t:x}, {len(res)} entries guessed')
        return sorted({x for x in res if x})
    def explore(s, start):
        f = Func(start); work = [(start, [])]
        while work:
            a, hist = work.pop()
            hist = list(hist)
            while a not in f.insns:
                if a != start and a in s.entries:   # falls/jumps into another function: tail call
                    f.leaders.add(a); break
                i = s.dis(a)
                if i is None: f.bad = f.bad or a; break
                f.insns[a] = i; hist.append(i)
                n = a+i.size; mn = i.mnemonic
                if mn == 'call':
                    if i.operands[0].type == X86_OP_IMM:
                        t = i.operands[0].imm & 0xffffffff
                        if s.pe.in_text(t): f.calls.add(t)
                elif mn == 'jmp':
                    op = i.operands[0]
                    if op.type == X86_OP_IMM:
                        t = op.imm & 0xffffffff; f.leaders.add(t); work.append((t, hist))
                    elif op.type == X86_OP_MEM and (op.mem.scale == 4 and op.mem.index or s.pe.relocs and (op.mem.base or op.mem.index)):
                        ts = s.jump_table(f, i, hist)
                        f.tables[a] = ts or []
                        for t in ts or []: f.leaders.add(t); work.append((t, hist))
                    break
                elif mn in JCC:
                    t = i.operands[0].imm & 0xffffffff
                    f.leaders.add(t); f.leaders.add(n); work.append((t, hist))
                elif mn.startswith('ret') or mn in ('iretd','hlt','int3','ud2'): break
                a = n
        return f
    def add_entries(s, todo):
        todo = list(todo)
        while todo:
            a = todo.pop()
            if a in s.funcs: continue
            f = s.funcs[a] = s.explore(a)
            for t in f.calls:
                s.entries.setdefault(t, 'call'); todo.append(t)
    def covered(s):
        return sorted((a, a+i.size) for f in s.funcs.values() for a, i in f.insns.items())
    def merge_cov(s):
        out = []
        for a, b in s.covered():
            if out and a <= out[-1][1]: out[-1][1] = max(out[-1][1], b)
            else: out.append([a, b])
        return out
    def ends_code(s, a):
        o = a-s.pe.base
        return s.pe.img[o-1] in (0x90, 0xcc, 0xc3) or s.pe.img[o-3] == 0xc2
    def plausible(s, a):
        f = s.explore(a)
        if f.bad: return False
        return not any(i.mnemonic in BADMN or any(not s.pe.relocs and o.type == X86_OP_REG and i.reg_name(o.reg) in ('cs','ds','es','fs','gs','ss')
                       or o.type == X86_OP_MEM and o.size not in (1, 2, 4, 8, 10) and i.mnemonic != 'lea' for o in i.operands)
                   for i in f.insns.values())
    def analyze(s):
        s.add_entries(list(s.entries))
        if s.pe.relocs: return s.analyze_exact()
        while True:
            # code pointers held as immediates/displacements or in data sections
            cand = {}
            for f in list(s.funcs.values()):
                tabs = {i.operands[0].mem.disp & 0xffffffff for a, i in f.insns.items() if a in f.tables}
                for i in f.insns.values():
                    if i.mnemonic in JCC or i.mnemonic in ('call', 'jmp'): continue
                    for o in i.operands:
                        if o.type == X86_OP_IMM:
                            v = o.imm & 0xffffffff
                            if s.pe.in_text(v): cand[v] = f'imm@{i.address:x}'
            for nm, va, sz, fl in s.pe.sections:
                if nm in ('.rdata', '.data', 'DGROUP'):
                    for a in range(va, va+sz-3, 4):
                        v = s.pe.u32(a)
                        if s.pe.in_text(v): cand[v] = f'data@{a:x}'
            cov = s.merge_cov(); st = [c[0] for c in cov]
            new = []
            for v, why in sorted(cand.items()):
                if v in s.entries: continue
                k = bisect.bisect_right(st, v)-1
                inside = k >= 0 and v < cov[k][1]
                prev = s.pe.img[v-1-s.pe.base]
                if inside:       # a function that an earlier one appeared to run into: give it its own entry
                    if v % 16 == 0 and s.ends_code(v) and s.plausible(v): new.append((v, why))
                    continue
                if (prev in (0x90, 0xcc, 0xc3) or v % 16 == 0 or s.pe.img[v-3-s.pe.base] == 0xc2 or why.startswith('imm') or (k >= 0 and v == cov[k][1])) and s.plausible(v):
                    new.append((v, why))
            if not new: 
                # gaps: undisturbed regions starting at 16-byte alignment after padding
                for (a, b), (c, d) in zip(cov, cov[1:]):
                    g = b
                    while g < c:
                        while g < c and s.pe.img[g-s.pe.base] in (0x90, 0xcc): g += 1
                        if g >= c: break
                        if any(t <= g < t+n for t, n in s.tablemem.items()):
                            t, n = next((t, n) for t, n in s.tablemem.items() if t <= g < t+n); g = t+n; continue
                        if g % 16 == 0 and s.ends_code(g) and s.plausible(g): new.append((g, 'gap')); break
                        g = (g | 15)+1
            if not new: break
            for v, why in new: s.entries.setdefault(v, why)
            s.add_entries([v for v, _ in new])
        # re-explore with the complete entry set so shared tails become tail calls
        s.funcs = {a: s.explore(a) for a in sorted(s.entries)}
        return s
    def analyze_exact(s):
        R = s.pe.relocs
        while True:
            cand = {s.pe.u32(a) for a in R if not s.pe.in_text(a)}
            for f in list(s.funcs.values()):
                for i in f.insns.values():
                    if i.mnemonic not in JCC and i.mnemonic not in ('call', 'jmp') and any(a in R for a in range(i.address+1, i.address+i.size-3)):
                        cand |= {o.imm & 0xffffffff for o in i.operands if o.type == X86_OP_IMM}
            new = [v for v in cand if s.pe.in_text(v) and v not in s.entries and v not in R and s.plausible(v)]
            if not new: break
            for v in new: s.entries[v] = 'address'
            s.add_entries(new)
        s.funcs = {a: s.explore(a) for a in sorted(s.entries)}
        return s
BADMN = {'in','out','insb','insd','outsb','outsd','arpl','bound','les','lds','hlt','iretd','into','aaa','aas','daa','das',
         'salc','ljmp','lcall','retf','sti','cli','enter','popal','pushal','icebp','int1','aam','aad','xlatb'}
