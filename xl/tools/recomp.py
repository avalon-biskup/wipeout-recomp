#!/usr/bin/env python3
"""Translate a PE32 x86 executable to C.  usage: recomp.py game.exe outdir [--extra extra.txt]"""
import sys, os, argparse
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from analyze import *

R32 = ['eax','ecx','edx','ebx','esp','ebp','esi','edi']
R16 = {'ax':'eax','cx':'ecx','dx':'edx','bx':'ebx','sp':'esp','bp':'ebp','si':'esi','di':'edi'}
R8L = {'al':'eax','cl':'ecx','dl':'edx','bl':'ebx'}
R8H = {'ah':'eax','ch':'ecx','dh':'edx','bh':'ebx'}
T = {1:'u8',2:'u16',4:'u32',8:'u64'}; ST = {1:'s8',2:'s16',4:'s32'}
CCALIAS = {'z':'e','nz':'ne','c':'b','nc':'ae','nae':'b','nb':'ae','na':'be','nbe':'a','nge':'l','nl':'ge','ng':'le','nle':'g'}
class Unsupported(Exception): pass

class Translator:
    def __init__(s, A): s.A = A; s.pe = A.pe; s.unsupported = []
    # ---- operands
    def get_reg(s, n):
        if n in R32: return f'c->{n}'
        if n in R16: return f'(u16)c->{R16[n]}'
        if n in R8L: return f'(u8)c->{R8L[n]}'
        if n in R8H: return f'(u8)(c->{R8H[n]}>>8)'
        raise Unsupported('reg '+n)
    def set_reg(s, n, v):
        if n in R32: return f'c->{n}={v};'
        if n in R16: r = R16[n]; return f'c->{r}=(c->{r}&0xffff0000u)|(u16)({v});'
        if n in R8L: r = R8L[n]; return f'c->{r}=(c->{r}&0xffffff00u)|(u8)({v});'
        if n in R8H: r = R8H[n]; return f'c->{r}=(c->{r}&0xffff00ffu)|((u32)(u8)({v})<<8);'
        raise Unsupported('reg '+n)
    def ea(s, i, o):
        m, p = o.mem, []
        if m.segment and i.reg_name(m.segment) == 'fs': p.append('c->fs')
        if m.base: p.append('c->'+i.reg_name(m.base))
        if m.index: p.append('c->'+i.reg_name(m.index)+(f'*{m.scale}u' if m.scale > 1 else ''))
        d = m.disp & 0xffffffff
        if d or not p: p.append(f'0x{d:x}u')
        return '+'.join(p)
    def get(s, i, o):
        if o.type == X86_OP_REG: return s.get_reg(i.reg_name(o.reg))
        if o.type == X86_OP_IMM: return f'0x{o.imm & ((1 << 8*o.size)-1):x}u'
        return f'L{o.size*8}(m,{s.ea(i,o)})'
    def put(s, i, o, v):
        if o.type == X86_OP_REG: return s.set_reg(i.reg_name(o.reg), v)
        return f'W{o.size*8}(m,{s.ea(i,o)},{v});'
    # ---- control flow
    def goto(s, f, t):
        if t in f.insns: return f'goto L_{t:08x};'
        if t in s.A.funcs: return f'{{f_{t:08x}(c,m); return;}}'
        return f'{{rc_call(c,m,0x{t:08x}u); return;}}'
    def rmw(s, i, o, body):
        """body computes `r`; memory destinations evaluate their address once, before anything changes."""
        if o.type == X86_OP_MEM:
            n = o.size*8
            return f'{{u32 _ea={s.ea(i,o)}; {body.replace("@", f"L{n}(m,_ea)")}; W{n}(m,_ea,r);}}'
        return f'{{{body.replace("@", s.get(i,o))}; {s.put(i,o,"r")}}}'
    def insn(s, f, i):
        mn, ops, n = i.mnemonic, i.operands, i.address+i.size
        o = ops[0] if ops else None
        G = lambda k: s.get(i, ops[k])
        pre, _, base = mn.rpartition(' ')
        if i.bytes[0] in (0x9b,) : return ''
        esc = next((b for b in i.bytes if b not in (0x66, 0x2e, 0x3e, 0x64, 0x9b)), 0)
        if 0xd8 <= esc <= 0xdf: return s.x87(i)
        if base in ('nop','wait','fwait'): return ''
        if base[:4] in ('movs','stos','lods','scas','cmps') and base[4:] in ('b','w','d') and (base[:4] != 'movs' or len(i.bytes) <= 3):
            k = {'b':1,'w':2,'d':4}[base[4:]]; x = f'{base[:4].upper()}({k*8},{T[k]})'
            if not pre and i.bytes[0] in (0xf2, 0xf3): pre = 'rep' if i.bytes[0] == 0xf3 else 'repne'       # capstone hides that of f2 a5
            if pre == 'rep': return f'REP({x})' if base[:4] not in ('scas','cmps') else f'REPE({x})'
            if pre == 'repe': return f'REPE({x})'
            if pre == 'repne' and base[:4] not in ('scas','cmps'): return f'REP({x})'
            if pre == 'repne': return f'REPNE({x})'
            return x+';'
        mn = base
        if mn == 'mov' and o.type == X86_OP_REG and i.reg_name(o.reg) in ('ds','es','gs'): return ''   # flat memory
        seg = lambda x: x.type == X86_OP_REG and i.reg_name(x.reg) in ('cs','ds','es','fs','gs','ss')
        if mn == 'mov' and seg(ops[1]): return s.put(i, o, '0x23u')
        if mn == 'push' and seg(o): return 'PUSH(0x23u);'
        if mn == 'pop' and seg(o): return '(void)POP();'
        if mn == 'enter' and not ops[1].imm: return f'PUSH(c->ebp); c->ebp=c->esp; c->esp-={o.imm}u;'
        if mn == 'mov': return s.put(i, o, G(1))
        if mn == 'movzx': return s.put(i, o, G(1))
        if mn == 'movsx': return s.put(i, o, f'({T[o.size]})({ST[ops[1].size]}){G(1)}')
        if mn == 'lea': return s.put(i, o, s.ea(i, ops[1]))
        if mn == 'push':
            v = G(0)
            if o.type == X86_OP_IMM: v = f'0x{o.imm & 0xffffffff:x}u'
            elif o.size == 2: return f'{{u16 v={v}; c->esp-=2; W16(m,c->esp,v);}}'
            return f'PUSH({v});'
        if mn == 'pop':
            if o.size == 2: return f'{{u16 v=L16(m,c->esp); c->esp+=2; {s.put(i,o,"v")}}}'
            return f'{{u32 v=POP(); {s.put(i,o,"v")}}}'
        if mn == 'leave': return 'c->esp=c->ebp; c->ebp=POP();'
        if mn == 'xchg':
            return f'{{{T[o.size]} a={G(0)},b={G(1)}; ' + (s.put(i,o,'b')+s.put(i,ops[1],'a') if o.type == X86_OP_MEM else s.put(i,ops[1],'a')+s.put(i,o,'b')) + '}'
        t = T[o.size] if o is not None and o.size in T else None
        if mn in ('add','sub','adc','sbb'):
            return s.rmw(i, o, f'{mn.upper()}({t},r,@,{G(1)})')
        if mn == 'cmp': return f'{{SUB({t},r,{G(0)},{G(1)}); (void)r;}}'
        if mn == 'test': return f'{{LOGIC({t},r,{G(0)}&{G(1)}); (void)r;}}'
        if mn in ('and','or','xor'):
            return s.rmw(i, o, f'LOGIC({t},r,@{dict(zip(("and","or","xor"),"&|^"))[mn]}{G(1)})')
        if mn in ('inc','dec','neg'): return s.rmw(i, o, f'{mn.upper()}({t},r,@)')
        if mn == 'not': return s.rmw(i, o, f'{t} r=({t})~@')
        if mn in ('shl','sal','shr','rol','ror','rcl','rcr','sar'):
            cnt = G(1) if len(ops) > 1 else '1'
            if mn == 'sar': return s.rmw(i, o, f'SAR({t},{ST[o.size]},r,@,{cnt})')
            return s.rmw(i, o, f'{"SHL" if mn == "sal" else mn.upper()}({t},r,@,{cnt})')
        if mn in ('shld','shrd'):
            a, b = ('(a<<n)|(b>>(32-n))','(a>>(32-n))&1') if mn == 'shld' else ('(a>>n)|(b<<(32-n))','(a>>(n-1))&1')
            return f'{{u32 a={G(0)},b={G(1)},n={G(2)}&31; if(n){{u32 r={a}; cf={b}; of=MSB(u32,a^r); SZ(u32,r); {s.put(i,o,"r")}}}}}'
        if mn in ('bt','bts','btr','btc'):
            upd = {'bts':'w|b','btr':'w&~b','btc':'w^b'}.get(mn)
            if o.type == X86_OP_MEM:
                off = f'+(u32)(((s32){G(1)}>>5)*4)' if ops[1].type == X86_OP_REG else ''
                return f'{{u32 k={G(1)},ea={s.ea(i,o)}{off},w=L32(m,ea),b=1u<<(k&31); cf=(w&b)!=0; {"W32(m,ea,"+upd+");" if upd else ""}}}'
            return f'{{u32 k={G(1)},w={G(0)},b=1u<<(k&31); cf=(w&b)!=0; {s.put(i,o,upd) if upd else ""}}}'
        if mn == 'imul' and len(ops) > 1:
            a, b = (G(1), G(2)) if len(ops) == 3 else (G(0), G(1))
            st = ST[o.size]
            return f'{{s64 w=(s64)({st})({a})*({st})({b}); cf=of=(w!=({st})w); {s.put(i,o,f"({t})w")}}}'
        if mn in ('mul','imul'):
            if o.size == 4:
                if mn == 'mul': return f'{{u64 w=(u64)c->eax*{G(0)}; c->eax=(u32)w; c->edx=(u32)(w>>32); cf=of=c->edx!=0;}}'
                return f'{{s64 w=(s64)(s32)c->eax*(s32){G(0)}; c->eax=(u32)w; c->edx=(u32)((u64)w>>32); cf=of=w!=(s32)w;}}'
            if o.size == 2:
                if mn == 'mul': return f'{{u32 w=(u32)(u16)c->eax*{G(0)}; {s.set_reg("ax","w")}{s.set_reg("dx","w>>16")} cf=of=(w>>16)!=0;}}'
                return f'{{s32 w=(s32)(s16)c->eax*(s16){G(0)}; {s.set_reg("ax","w")}{s.set_reg("dx","(u32)w>>16")} cf=of=w!=(s16)w;}}'
            if mn == 'mul': return f'{{u32 w=(u32)(u8)c->eax*{G(0)}; {s.set_reg("ax","w")} cf=of=(w>>8)!=0;}}'
            return f'{{s32 w=(s32)(s8)c->eax*(s8){G(0)}; {s.set_reg("ax","w")} cf=of=w!=(s8)w;}}'
        if mn in ('div','idiv'):
            tr = f'rc_trap(c,0x{i.address:x}u,"divide error");'
            S = mn == 'idiv'
            if o.size == 4:
                if S: return f'{{s64 w=(s64)(((u64)c->edx<<32)|c->eax); s64 d=(s32){G(0)}; if(!d||(d==-1&&w==INT64_MIN)) {tr} s64 q=w/d; if(q!=(s32)q) {tr} c->eax=(u32)q; c->edx=(u32)(w%d);}}'
                return f'{{u64 w=((u64)c->edx<<32)|c->eax; u32 d={G(0)}; if(!d||(w/d)>>32) {tr} c->eax=(u32)(w/d); c->edx=(u32)(w%d);}}'
            if o.size == 2:
                w = '((c->edx&0xffff)<<16)|(c->eax&0xffff)'
                if S: return f'{{s64 w=(s32)({w}); s64 d=(s16){G(0)}; if(!d||w/d!=(s16)(w/d)) {tr} {s.set_reg("ax","w/d")}{s.set_reg("dx","w%d")}}}'
                return f'{{u32 w={w}; u32 d={G(0)}; if(!d||(w/d)>>16) {tr} {s.set_reg("ax","w/d")}{s.set_reg("dx","w%d")}}}'
            if S: return f'{{s32 w=(s16)c->eax; s32 d=(s8){G(0)}; if(!d||w/d!=(s8)(w/d)) {tr} {s.set_reg("ax","(u8)(w/d)|((u32)(u8)(w%d)<<8)")}}}'
            return f'{{u32 w=(u16)c->eax; u32 d={G(0)}; if(!d||(w/d)>>8) {tr} {s.set_reg("ax","(u8)(w/d)|((w%d)<<8)")}}}'
        if mn == 'cdq': return 'c->edx=(u32)((s32)c->eax>>31);'
        if mn == 'cwde': return 'c->eax=(u32)(s16)c->eax;'
        if mn == 'cbw': return s.set_reg('ax', '(s8)c->eax')
        if mn == 'cwd': return s.set_reg('dx', '(s16)c->eax>>15')
        if mn == 'cld': return 'c->df=0;'
        if mn == 'std': return 'c->df=1;'
        if mn == 'clc': return 'cf=0;'
        if mn == 'stc': return 'cf=1;'
        if mn == 'cmc': return 'cf=!cf;'
        if mn == 'pushal': return '{u32 s=c->esp; PUSH(c->eax);PUSH(c->ecx);PUSH(c->edx);PUSH(c->ebx);PUSH(s);PUSH(c->ebp);PUSH(c->esi);PUSH(c->edi);}'
        if mn == 'popal': return 'c->edi=POP();c->esi=POP();c->ebp=POP();(void)POP();c->ebx=POP();c->edx=POP();c->ecx=POP();c->eax=POP();'
        if mn == 'xlatb': return s.set_reg('al', 'L8(m,c->ebx+(u8)c->eax)')
        if mn == 'cpuid': return 'c->eax=c->eax?0x543:1; c->ebx=c->ecx=0; c->edx=0x1bf;'      # a Pentium without MMX
        if mn == 'sahf': return 'pf=(c->eax>>10)&1; cf=(c->eax>>8)&1; zf=(c->eax>>14)&1; sf=(c->eax>>15)&1;'
        if mn == 'lahf': return s.set_reg('ah', '2|cf|(zf<<6)|(sf<<7)')
        if mn == 'bswap': return s.put(i, o, f'__builtin_bswap32({G(0)})')
        if mn.startswith('set'):
            cc = CCALIAS.get(mn[3:], mn[3:]); s.chkcc(cc); return s.put(i, o, f'CC_{cc}')
        if mn in JCC:
            tg = s.goto(f, o.imm & 0xffffffff)
            if mn == 'jecxz': return f'if(!c->ecx) {tg}'
            if mn == 'loop': return f'if(--c->ecx) {tg}'
            if mn == 'loope': return f'if(--c->ecx && zf) {tg}'
            if mn == 'loopne': return f'if(--c->ecx && !zf) {tg}'
            if mn == 'jcxz': raise Unsupported(mn)
            cc = CCALIAS.get(mn[1:], mn[1:]); s.chkcc(cc); return f'if(CC_{cc}) {tg}'
        if mn == 'jmp':
            if o.type == X86_OP_IMM: return s.goto(f, o.imm & 0xffffffff)
            cs = ''.join(f' case 0x{t:x}u: {s.goto(f,t)}' for t in f.tables.get(i.address, []))
            return f'{{u32 t={G(0)}; switch(t){{{cs} default: rc_call(c,m,t); return;}}}}'
        if mn == 'call':
            if o.type == X86_OP_IMM:
                t = o.imm & 0xffffffff
                if t in s.A.funcs: return f'PUSH(0x{n:x}u); f_{t:08x}(c,m);'
                return f'PUSH(0x{n:x}u); rc_call(c,m,0x{t:x}u);'
            return f'{{u32 t={G(0)}; PUSH(0x{n:x}u); rc_call(c,m,t);}}'
        if mn == 'ret': return f'c->esp+={4+(o.imm if ops else 0)}; return;'
        if mn == 'int3': return f'rc_trap(c,0x{i.address:x}u,"int3");'
        raise Unsupported(mn)
    def chkcc(s, cc):
        if cc in ('np','pe','po'): raise Unsupported('parity condition')
    def x87(s, i):
        b = bytes(i.bytes)
        k = next(x for x in range(len(b)) if 0xd8 <= b[x] <= 0xdf); op, mr = b[k], b[k+1]
        reg, rm = (mr >> 3) & 7, mr & 7
        ar = lambda a, b_, r: {0:f'{a}+{b_}',1:f'{a}*{b_}',4:f'{a}-{b_}',5:f'{b_}-{a}',6:f'{a}/{b_}',7:f'{b_}/{a}'}[r]
        if mr < 0xc0:
            o = next(x for x in i.operands if x.type == X86_OP_MEM); e = s.ea(i, o)
            if op in (0xd8, 0xdc, 0xda, 0xde):
                v = {0xd8:f'(double)LF32(m,{e})',0xdc:f'LF64(m,{e})',0xda:f'(double)(s32)L32(m,{e})',0xde:f'(double)(s16)L16(m,{e})'}[op]
                if reg in (2, 3): return f'rc_fcom(c,ST(0),{v});' + ('FPOP();' if reg == 3 else '')
                return f'ST(0)={ar("ST(0)", v, reg)};'
            return_ = {
                (0xd9,0):f'FPUSH((double)LF32(m,{e}));',(0xd9,2):f'WF32(m,{e},(float)ST(0));',(0xd9,3):f'WF32(m,{e},(float)ST(0));FPOP();',
                (0xd9,5):f'c->fcw=L16(m,{e});',(0xd9,7):f'W16(m,{e},c->fcw);',
                (0xdd,0):f'FPUSH(LF64(m,{e}));',(0xdd,2):f'WF64(m,{e},ST(0));',(0xdd,3):f'WF64(m,{e},ST(0));FPOP();',(0xdd,7):f'W16(m,{e},FSW());',
                (0xdb,0):f'FPUSH((double)(s32)L32(m,{e}));',(0xdb,2):f'W32(m,{e},rc_fist32(rc_round(c,ST(0))));',(0xdb,3):f'W32(m,{e},rc_fist32(rc_round(c,ST(0))));FPOP();',
                (0xdb,5):f'FPUSH(rc_ld80(m,{e}));',(0xdb,7):f'rc_st80(m,{e},ST(0));FPOP();',
                (0xdf,0):f'FPUSH((double)(s16)L16(m,{e}));',(0xdf,2):f'W16(m,{e},rc_fist16(rc_round(c,ST(0))));',(0xdf,3):f'W16(m,{e},rc_fist16(rc_round(c,ST(0))));FPOP();',
                (0xdf,5):f'FPUSH((double)(s64)L64(m,{e}));',(0xdf,7):f'W64(m,{e},rc_fist64(rc_round(c,ST(0))));FPOP();',
            }.get((op, reg))
            if return_: return return_
            raise Unsupported(f'x87 {i.mnemonic} {i.op_str}')
        if op == 0xd8:
            if reg in (2, 3): return f'rc_fcom(c,ST(0),ST({rm}));' + ('FPOP();' if reg == 3 else '')
            return f'ST(0)={ar("ST(0)", f"ST({rm})", reg)};'
        if op in (0xdc, 0xde):
            if op == 0xde and mr == 0xd9: return 'rc_fcom(c,ST(0),ST(1));FPOP();FPOP();'
            if reg in (2, 3): raise Unsupported('x87 '+i.mnemonic)
            # DC/DE register forms: /4 = fsubr (st0-sti), /5 = fsub (sti-st0), likewise /6, /7
            return f'ST({rm})={ar("ST(0)", f"ST({rm})", reg)};' + ('FPOP();' if op == 0xde else '')
        if op == 0xd9:
            if mr < 0xc8: return f'FPUSH(ST({rm}));'
            if mr < 0xd0: return f'{{double t=ST(0); ST(0)=ST({rm}); ST({rm})=t;}}'
            r = {0xd0:'',0xe0:'ST(0)=-ST(0);',0xe1:'ST(0)=fabs(ST(0));',0xe4:'rc_fcom(c,ST(0),0.0);',0xe5:'rc_fxam(c);',
                 0xe8:'FPUSH(1.0);',0xe9:'FPUSH(3.321928094887362348);',0xea:'FPUSH(1.442695040888963407);',0xeb:'FPUSH(M_PI);',
                 0xec:'FPUSH(0.301029995663981195);',0xed:'FPUSH(0.693147180559945309);',0xee:'FPUSH(0.0);',
                 0xf0:'ST(0)=expm1(ST(0)*M_LN2);',0xf1:'ST(1)=ST(1)*log2(ST(0));FPOP();',0xf2:'ST(0)=tan(ST(0));FPUSH(1.0);',
                 0xf3:'ST(1)=atan2(ST(1),ST(0));FPOP();',0xf8:'ST(0)=fmod(ST(0),ST(1));c->fsw&=(u16)~0x4700;',0xfa:'ST(0)=sqrt(ST(0));',
                 0xfb:'{double t=ST(0);ST(0)=sin(t);FPUSH(cos(t));}',0xfc:'ST(0)=rc_round(c,ST(0));',0xfd:'ST(0)=ldexp(ST(0),(int)trunc(ST(1)));',
                 0xfe:'ST(0)=sin(ST(0));c->fsw&=(u16)~0x400;',0xff:'ST(0)=cos(ST(0));c->fsw&=(u16)~0x400;'}.get(mr)
            if r is not None: return r
        if op == 0xdb and mr == 0xe2: return 'c->fsw&=0x7f00;'
        if op == 0xdb and mr == 0xe3: return 'c->fcw=0x37f;c->fsw=0;c->top=0;'
        if op == 0xdd and reg in (2, 3): return f'ST({rm})=ST(0);' + ('FPOP();' if reg == 3 else '')
        if op == 0xdd and reg == 0: return ''
        if op == 0xdf and mr == 0xe0: return s.set_reg('ax', 'FSW()')
        raise Unsupported(f'x87 {i.mnemonic} {b.hex()}')
    # ---- functions
    def func(s, f):
        out = [f'void f_{f.addr:08x}(CPU *restrict c, u8 *restrict m) {{ FLAGS ENTER(0x{f.addr:x}u);']
        order = sorted(f.insns)
        if order[0] != f.addr: out.append(f'goto L_{f.addr:08x};')
        lead = f.leaders | {f.addr}
        for k, a in enumerate(order):
            i = f.insns[a]
            lab = f'L_{a:08x}: ' if a in lead else ''
            try: code = s.insn(f, i)
            except Unsupported as e:
                s.unsupported.append((a, i.mnemonic, i.op_str, str(e)))
                code = f'rc_trap(c,0x{a:x}u,"untranslated {i.mnemonic}");'
            out.append(f'{lab}{code or ";"} // {a:x} {i.mnemonic} {i.op_str}')
            n = a+i.size
            if i.mnemonic == 'jmp' or i.mnemonic.startswith('ret') or i.mnemonic in ('int3','hlt','ud2','iretd'): continue
            if k+1 == len(order) or order[k+1] != n: out.append(s.goto(f, n))
        out.append('}')
        return '\n'.join(out)

def flag_lint(A):
    """Report flags that cross a call/return, which the local-flag model cannot carry."""
    W = {'add','sub','cmp','test','and','or','xor','inc','dec','neg','shl','shr','sar','sal','imul','mul','adc','sbb','sahf','bt','bts','rol','ror','rcr','rcl','div','idiv'}
    res = set()
    for f in A.funcs.values():
        for start in [f.addr]+[a+i.size for a, i in f.insns.items() if i.mnemonic == 'call']:
            a = start
            while a in f.insns:
                i = f.insns[a]; mn = i.mnemonic
                if mn in ('adc','sbb','rcr','rcl','lahf') or (mn in JCC and mn not in ('loop','jecxz')) or mn.startswith('set'): res.add(a); break
                if mn in W or mn in ('call','jmp') or mn.startswith('ret') or 'scas' in mn or 'cmps' in mn: break
                a += i.size
    return sorted(res)

def load_patches(path):
    """Deliberate changes to the game, see patches.txt."""
    imm, after, wrap = {}, {}, set()
    for l in open(path) if os.path.exists(path) else []:
        w = l.split('#')[0].strip().split(None, 3)
        if not w: continue
        a = int(w[1], 16)
        if w[0] == 'imm': imm[a] = (w[2], w[3].strip())
        elif w[0] == 'after': after[a] = ' '.join(w[2:])
        elif w[0] == 'wrap': wrap.add(a)
    return imm, after, wrap

def apply_patches(code, imm, after, wrap):
    import re
    left = set(imm) | set(after); out = []
    for a, text in code:
        L = text.split('\n')
        for k, l in enumerate(L):
            m = re.search(r' // ([0-9a-f]+) ', l)
            if not m: continue
            x = int(m[1], 16); c, rest = l[:m.start()], l[m.start():]
            if x in imm:
                old, new = imm[x]
                if c.count(old+'u') != 1: sys.exit(f'patch {x:x}: {old} not found once in {c}')
                c = c.replace(old+'u', f'({new})'); left.discard(x)
            if x in after: c += ' ' + after[x]; left.discard(x)
            L[k] = c + rest
        if a in wrap: L[0] = L[0].replace(f'void f_{a:08x}(', f'void f_{a:08x}_orig(', 1)
        out.append((a, '\n'.join(L)))
    if left: sys.exit('patches not applied: ' + ' '.join(hex(x) for x in left))
    return out

def main():
    ap = argparse.ArgumentParser(); ap.add_argument('exe'); ap.add_argument('out')
    ap.add_argument('--extra', help='file of extra function addresses (hex, one per line)')
    ap.add_argument('--patches', help='file of changes to apply (patches.txt)')
    ap.add_argument('--relocs', action='store_true', help='trust the relocation table of the program')
    ap.add_argument('--parts', type=int, default=24)
    o = ap.parse_args()
    extra = [int(l.split('#')[0], 16) for l in open(o.extra) if l.split('#')[0].strip()] if o.extra and os.path.exists(o.extra) else []
    pe = PE(o.exe, o.relocs); A = Analyzer(pe, extra).analyze()
    # The C library's log, exp and pow: `mov edx, table; jmp helper`; the helper picks a routine from the table, by the kind of number.
    for f in list(A.funcs.values()):
        l = [f.insns[k] for k in sorted(f.insns)]
        for i, j in zip(l, l[1:]):
            if i.mnemonic == 'mov' and i.op_str.startswith('edx, 0x') and j.mnemonic == 'jmp' and j.op_str.startswith('0x') and not pe.in_text(i.operands[1].imm):
                t = (i.operands[1].imm & 0xffffffff) + 16; k = 0
                while k < 16 and pe.in_text(pe.u32(t + 4*k)): extra.append(pe.u32(t + 4*k)); k += 1
    A = Analyzer(pe, sorted(set(extra))).analyze(); X = Translator(A)
    os.makedirs(o.out, exist_ok=True)
    code = [(a, X.func(f)) for a, f in sorted(A.funcs.items())]
    # A number in the data that looks like an address in the middle of an instruction gives nonsense: it is never called.
    import re
    for k, (a, t) in enumerate(code):
        if set(re.findall(r'goto (L_[0-9a-f]+)', t)) - set(re.findall(r'^(L_[0-9a-f]+):', t, re.M)):
            code[k] = (a, f'void f_{a:08x}(CPU *restrict c, u8 *restrict m) {{ rc_trap(c,0x{a:x}u,"not code"); }}'); print(f'not code: {a:x}')
    wrap = set()
    if o.patches: imm, after, wrap = load_patches(o.patches); code = apply_patches(code, imm, after, wrap)
    tot = sum(len(c) for _, c in code); parts, cur, sz = [], [], 0
    for x in code:
        cur.append(x[1]); sz += len(x[1])
        if sz > tot/o.parts: parts.append(cur); cur, sz = [], 0
    if cur: parts.append(cur)
    def write(name, text):
        p = os.path.join(o.out, name)
        if not os.path.exists(p) or open(p).read() != text: open(p, 'w').write(text)
    for old in os.listdir(o.out):
        if old.startswith('code_') and int(old[5:-2]) >= len(parts): os.remove(os.path.join(o.out, old))
    write('funcs.h', '#pragma once\n#include "recomp.h"\n' + ''.join(f'void f_{a:08x}(CPU *restrict c, u8 *restrict m);\n' for a, _ in code) + ''.join(f'void f_{a:08x}_orig(CPU *restrict c, u8 *restrict m);\n' for a in sorted(wrap)))
    for k, p in enumerate(parts): write(f'code_{k:02d}.c', '#include "funcs.h"\n' + '\n'.join(p) + '\n')
    write('table.c', '#include "funcs.h"\nconst rc_entry rc_entries[]={\n' + ''.join(f'{{0x{a:x}u,f_{a:08x}}},\n' for a, _ in code) +
          f'}};\nconst u32 rc_entry_count={len(code)};\n')
    write('imports.c', '#include "image.h"\nconst rc_import rc_imports[]={\n' +
          ''.join(f'{{0x{a:x}u,"{d}","{n}"}},\n' for a, (d, n) in sorted(pe.imports.items())) + f'}};\nconst u32 rc_import_count={len(pe.imports)};\n'
          f'const u32 rc_image_base=0x{pe.base:x}u,rc_image_size=0x{pe.size:x}u,rc_image_entry=0x{pe.entry:x}u;\n')
    print(f'{len(code)} functions, {sum(len(f.insns) for f in A.funcs.values())} instructions, {len(parts)} files')
    print(f'untranslated: {len(X.unsupported)}')
    for u in X.unsupported[:40]: print('  %x %s %s (%s)' % u)
    fl = flag_lint(A); print('flags across call boundary:', [hex(a) for a in fl])
if __name__ == '__main__': main()
