#!/usr/bin/env python3
"""Static recompiler: 32-bit flat LE (Watcom/DOS4GW) -> C.
usage: recomp.py game.exe outdir [extra_entries.txt]   (MOVIE.EXE, the intro player, becomes a second module)
Each guest function becomes one C function operating on the global cpu state `c` and guest memory."""
import sys, os
sys.path.insert(0, sys.path[0]); from le import LE
from capstone import *; from capstone.x86 import *
exe, out = sys.argv[1], sys.argv[2]
L = LE(exe); md = Cs(CS_ARCH_X86, CS_MODE_32); md.detail = True
CB = L.objs[0]['base']; CE = CB + L.objs[0]['size']; code = bytes(L.objs[0]['mem'])
HOOKS = {0x16640c: 'hook_flip();',       # native code injected at function entry
    # widescreen (runtime/wide.c): shift x at the two polygon edge walkers, widen the clip box, spread the HUD
    0x165b7d: 'ws_edge_tex();', 0x165cb6: 'ws_edge_flat();', 0x1672d5: 'ws_flat_quad();if(gfx_flat())RET(4);', 0x164100: 'ws_frame();', 0x123b7c: 'ws_hud_text();',
    # modern renderer (runtime/gfx.c)
    0x163dc0: 'if(gfx_rotate())RET(4);', 0x163ecd: 'if(gfx_project())RET(4);', 0x162ba4: 'if(gfx_projectn())RET(8);', 0x15e51c: 'if(gfx_nclip())RET(4);', 0x151aa0: 'gfx_farvert();',
    0x167456: 'if(gfx_tex())RET(4);', 0x166cf5: 'if(gfx_sprite())RET(4);', 0x166c09: 'if(gfx_glyph())RET(4);', 0x131c50: 'gfx_race_reset();',
    # rumble (runtime/rumble.c)
    0x12d1ec: 'rumble_wall(c.r[0]);', 0x12d3e8: 'rumble_wall(c.r[0]);', 0x12e428: 'rumble_sfx3();', 0x12e0f4: 'rumble_sfx();',
    0x179027: 'sb_wide();'}                # sound driver: mixed block about to be clipped to 8 bits
def _sub(*pairs): return lambda c: [c := (c.replace(a, b) if a in c else sys.exit(f'widescreen patch no longer matches: {a} in {c}')) for a, b in pairs][-1]
W320 = _sub(('0x140u', '(u32)ws_w'))
PATCHES = {a: W320 for a in (0x1641e3,0x1641eb,0x16424e,0x16430f,0x164317,0x165240,0x165247,0x165343,0x16527a,0x165a77,0x166cde,0x166dd1,0x166ec8,0x166fc1)}
PATCHES[0x16534a] = _sub(('0x280u', '(u32)(ws_w*2)'))
for _a in (0x16644c, 0x166476): PATCHES[_a] = _sub(('0x3e80u', '(u32)(ws_w*50)'))
PATCHES[0x16439b] = _sub(('0xfa00u', '(u32)(ws_w*200)'))
for _a in (0x164296, 0x16435f, 0x164391): PATCHES[_a] = lambda c: 'c.r[2]=c.r[0]*(u32)ws_w;'     # y*320 -> y*width
for _a in (0x166c79, 0x166d6e, 0x166e5a, 0x166f51): PATCHES[_a] = lambda c: c + 'W16(1,c.r[1]+ws_off);'  # sprite x
for _a, _v in ((0x122a10, '0xb3u'), (0x122a52, '0xb3u'), (0x122a96, '0xb3u'), (0x124e0d, '0x126u')): PATCHES[_a] = _sub((_v, f'({_v}+(u32)ws_off)'))  # speed bar, shield stars
PATCHES[0x15bfe5] = lambda c: 'ws_background();c.r[1]=0;'
PATCHES[0x1642ad] = lambda c: 'gfx_ot_begin();' + c          # ordering table about to be drawn
PATCHES[0x1643c5] = lambda c: 'gfx_ot_end();' + c            # ... and finished
PATCHES[0x11a5a2] = lambda c: c + 'gfx_track(c.r[0]&0xff);'  # draw distance: more track, more scenery, ships from further away
PATCHES[0x11af4f] = lambda c: c + 'gfx_track(0);'
PATCHES[0x11b5dd] = lambda c: c + 'gfx_scenery();'
PATCHES[0x11c702] = _sub(('0x7d0u', '0xf80u')); PATCHES[0x11c754] = _sub(('0x640u', '0xf80u'))
PATCHES[0x11b568] = _sub(('0xa0u', '(u32)(160+ws_off)'))     # scenery frustum test knows about widescreen
PATCHES[0x131d6c] = lambda c: 'pace_idle();' + c             # 60 fps: every tick is drawn twice
PATCHES[0x131d65] = lambda c: 'if(gfx_ghost_end())goto L131dcc;rumble_tick();' + c
PATCHES[0x131dcc] = lambda c: 'gfx_ghost_begin();' + c
for _a, _r in ((0x128501,1),(0x128bb6,1),(0x1291e8,0),(0x129972,3),(0x12a48a,3)): PATCHES[_a] = (lambda r: lambda c: f'rumble_hit(c.r[{r}]);' + c)(_r)  # weapon hits ship
# Silverstream (tracks 9 and 13): 5th place or better qualifies, instead of 3rd
for _a in (0x12437f, 0x124540, 0x125b90, 0x130c4a, 0x130d07, 0x130d66, 0x130e1f, 0x131027): PATCHES[_a] = _sub(('b=0x3u', 'b=(r32(0x480b44)==9||r32(0x480b44)==13)?5:3'))
# --drive: from start-up straight into one race, no title or menus, and out again afterwards
PATCHES[0x118008] = lambda c: 'if(drive_slot){w32(c.r[5]+0x72,0);goto L11820b;}' + c     # 0x72: demo race
PATCHES[0x118273] = lambda c: 'if(!drive_setup()){' + c + '}'
# Scenery sprites (157e0c). One whose anchor has no real screen position must not be drawn; and one off the screen made the
# original lose its place in the object, dropping everything after it
PATCHES[0x158c3b] = lambda c: 'if((s16)r16(c.r[7]+2*c.r[2])>=2048)c.r[0]|=0x40;' + c
for _a in (0x158e68, 0x158e74, 0x158e80, 0x158e8c): PATCHES[_a] = _sub(('L15909c', 'L15908d'))
EXTRA_LABELS = {0x131dcc}
REMAP = (('0x1e4734u', 'WS_RECIP'), ('0x394734u', 'WS_LOWRES'))   # tables/buffers too small for wider screens
RANGE_DS = (0x171d10, 0x172000)          # startup code really does change DS
MOVIE = os.path.basename(exe).upper() == 'MOVIE.EXE'; MOD, PRE = ('movie', 'mv_') if MOVIE else ('game', 'f_')
if MOVIE: HOOKS, PATCHES, EXTRA_LABELS, REMAP, RANGE_DS = {}, {}, set(), (), (0x110504, 0x1106ab)
cache = {}
def dec(a):
    if a not in cache: cache[a] = next(md.disasm(code[a-CB:a-CB+16], a, 1), None) if CB <= a < CE else None
    return cache[a]
def imm(o): return o.imm & 0xffffffff
tables = {}; slots = set()
def table_of(i):
    """addresses listed in the jump/call table used by `jmp/call [reg*4+T]`"""
    o = i.operands[0]
    if o.type != X86_OP_MEM or not (o.mem.index and o.mem.scale == 4 or i.mnemonic == 'jmp' and o.mem.base and L.obj_of(o.mem.disp & 0xffffffff) == 1): return []
    t = o.mem.disp & 0xffffffff; r = []
    if t not in tables:
        tables[t] = r
        if MOVIE and o.mem.scale == 4:      # its command tables have holes
            r += [L.fix[q] for q in range(t, t+0x80, 4) if q in L.fix and L.obj_of(L.fix[q]) == 1]; return r
        while t in L.fix and L.obj_of(L.fix[t]) == 1 and (t == (o.mem.disp & 0xffffffff) or t not in tables):
            r.append(L.fix[t])
            if L.obj_of(t) == 1 or i.mnemonic == 'jmp': slots.add(t)
            t += 4
    return tables[o.mem.disp & 0xffffffff]
ISJ = lambda i: CS_GRP_JUMP in i.groups
ISC = lambda i: i.mnemonic in ('call', 'notrack call')
def enders(i): return i.mnemonic in ('jmp','ljmp','ret','retf','iretd','iret')
def is_loop(i): return i.mnemonic in ('loop','loope','loopne')
# ---- pass 1: discover everything
seen = set(); entries = set(); funcs_todo = [L.entry]
def discover(start):
    st = [start]
    while st:
        a = st.pop()
        while a not in seen:
            i = dec(a)
            if not i: break
            seen.add(a)
            if ISC(i):
                if i.operands[0].type == X86_OP_IMM: entries.add(imm(i.operands[0])); st.append(imm(i.operands[0]))
                else:
                    for t in table_of(i): entries.add(t); st.append(t)
            elif ISJ(i) or is_loop(i):
                o = i.operands[0]
                if o.type == X86_OP_IMM: st.append(imm(o))
                else: st += table_of(i)
            else:
                for o in i.operands:
                    if o.type == X86_OP_IMM and any(L.fix.get(q) == imm(o) for q in range(a, a+i.size)) and L.obj_of(imm(o)) == 1 and imm(o) not in L.fix:   # (in L.fix = it points at a pointer table)
                        entries.add(imm(o)); st.append(imm(o))
            if enders(i): break
            a += i.size
entries.add(L.entry); discover(L.entry)
if len(sys.argv) > 3 and os.path.exists(sys.argv[3]):
    for l in open(sys.argv[3]):
        l = l.split('#')[0].strip()
        if l: entries.add(int(l,16)); discover(int(l,16))
for rnd in range(3):
    for a, t in sorted(L.fix.items()):
        if L.obj_of(a) != 1 and L.obj_of(t) == 1 and a not in slots: entries.add(t); discover(t)
if MOVIE:      # handler tables live between its functions: any relocated code pointer that is not part of an instruction
    while True:
        inside = {a+k for a in seen for k in range(cache[a].size)}
        new = [t for a, t in L.fix.items() if L.obj_of(a) == 1 and a not in inside and L.obj_of(t) == 1 and t not in seen]
        if not new: break
        for t in new: entries.add(t); discover(t)
    entries |= {t for a, t in L.fix.items() if L.obj_of(a) == 1 and a not in inside and L.obj_of(t) == 1}
    # The player is two threads that swap stacks inside the timer interrupt, so any call may be returned to with no
    # C frame left for it: make every return site an entry point.
    entries |= {a+cache[a].size for a in seen if ISC(cache[a])}
entries = {e for e in entries if CB <= e < CE}
# ---- operand helpers
R32 = ['eax','ecx','edx','ebx','esp','ebp','esi','edi']; R16 = [r[1:] for r in R32]; R8 = ['al','cl','dl','bl','ah','ch','dh','bh']
SEG = {'es':0,'cs':1,'ss':2,'ds':3,'fs':4,'gs':5}
RN = {}
for k,n in enumerate(R32): RN[n] = (k,4,0)
for k,n in enumerate(R16): RN[n] = (k,2,0)
for k,n in enumerate(R8): RN[n] = (k&3,1,k>>2)
U = {1:'u8',2:'u16',4:'u32',8:'u64'}; S = {1:'s8',2:'s16',4:'s32',8:'s64'}
def rn(i,o): return i.reg_name(o.reg)
class Unimpl(Exception): pass
def ea(i,o):
    m = o.mem; p = []
    sg = i.reg_name(m.segment) if m.segment else None
    if sg in ('es','fs','gs'): p.append(f'c.sb[{SEG[sg]}]')
    elif RANGE_DS[0] <= i.address < RANGE_DS[1] and sg != 'cs' and not (m.base and i.reg_name(m.base) in('esp','ebp')): p.append('c.sb[3]')
    for r,s in ((m.base,1),(m.index,m.scale)):
        if r:
            n = i.reg_name(r)
            if n not in RN: raise Unimpl('ea '+n)
            k,sz,_ = RN[n]
            if sz != 4: raise Unimpl('16-bit ea')
            p.append(f'c.r[{k}]' + (f'*{s}u' if s > 1 else ''))
    if m.disp or not p: p.append(f'{m.disp & 0xffffffff:#x}u')
    return '(u32)(' + '+'.join(p) + ')'
def rreg(n):
    if n in SEG: return f'c.seg[{SEG[n]}]'
    if n not in RN: raise Unimpl('reg '+n)
    k,sz,h = RN[n]
    return f'c.r[{k}]' if sz==4 else f'(u16)c.r[{k}]' if sz==2 else f'(u8)(c.r[{k}]>>8)' if h else f'(u8)c.r[{k}]'
def wreg(n,v):
    if n in SEG: return f'setseg({SEG[n]},{v});'
    k,sz,h = RN[n]
    return f'c.r[{k}]={v};' if sz==4 else f'W16({k},{v});' if sz==2 else f'WH({k},{v});' if h else f'WL({k},{v});'
def rd(i,o,sz=None):
    sz = sz or o.size
    if o.type == X86_OP_REG: return rreg(rn(i,o))
    if o.type == X86_OP_IMM: return f'{o.imm & ((1<<(8*sz))-1):#x}u'
    return f'r{sz*8}({ea(i,o)})'
def wr(i,o,v):
    if o.type == X86_OP_REG: return wreg(rn(i,o), v)
    return f'w{o.size*8}({ea(i,o)},{v});'
CC = {'o':'c.of','b':'c.cf','e':'c.zf','be':'(c.cf|c.zf)','s':'c.sf','p':'PAR(c.pr)','l':'(c.sf!=c.of)','le':'(c.zf|(c.sf!=c.of))'}
for n,p in (('no','o'),('ae','b'),('ne','e'),('a','be'),('ns','s'),('np','p'),('ge','l'),('g','le')): CC[n] = '!'+CC[p]
CCF = {'o':'O','b':'C','e':'Z','be':'CZ','s':'S','p':'P','l':'SO','le':'ZSO','no':'O','ae':'C','ne':'Z','a':'CZ','ns':'S','np':'P','ge':'SO','g':'ZSO'}
ALL = frozenset('CZSOP'); NONE = frozenset()
F = frozenset
LOGIC = ('and','or','xor','test')
def flagrw(i):
    """(reads, may-write/kills) of the arithmetic flags"""
    m = i.mnemonic
    if m in ('add','sub','cmp','neg') or m in LOGIC: return NONE, ALL
    if m in ('adc','sbb'): return F('C'), ALL
    if m in ('inc','dec'): return NONE, F('ZSOP')
    if m in ('shl','sal','shr','sar'):
        n = i.operands[1].imm & 31 if len(i.operands) > 1 and i.operands[1].type == X86_OP_IMM else (1 if len(i.operands)==1 else 0)
        return (NONE, ALL) if n else (ALL, NONE)
    if m in ('imul','mul'): return NONE, F('CO')
    if m in ('clc','stc'): return NONE, F('C')
    if m == 'cmc': return F('C'), NONE
    if m[0] == 'j' and m not in ('jmp','jecxz','jcxz') and m[1:] in CCF: return F(CCF[m[1:]]), NONE
    if m.startswith('set') and m[3:] in CCF: return F(CCF[m[3:]]), NONE
    if m in ('mov','lea','push','pop','movzx','movsx','xchg','not','cwde','cdq','cbw','cwd','nop','jmp','leave','enter','cld','std','cli','movsd','movsb','movsw','stosd','stosb','stosw','lodsb','rep movsd','rep movsb','rep movsw','rep stosd','in','out','pushal','popal','pushaw','popaw','jecxz') or (m[0]=='f' and m!='fcomi') or m in ('div','idiv'): 
        if m=='jmp' and i.operands[0].type != X86_OP_IMM: return (NONE,NONE)
        return NONE, NONE
    return ALL, NONE     # conservative: anything else reads everything
def setf(live, sz, **kw):
    """emit only live flags. kw: C,O expressions; Z/S/P derive from r"""
    s = ''; t = U[sz]; b = sz*8-1
    if 'C' in live and 'C' in kw: s += f'c.cf={kw["C"]};'
    if 'O' in live and 'O' in kw: s += f'c.of={kw["O"]};'
    if 'Z' in live: s += f'c.zf=({t})r==0;'
    if 'S' in live: s += f'c.sf=({t})r>>{b};'
    if 'P' in live: s += 'c.pr=(u8)r;'
    return s
# ---- x87 by raw opcode
ARI = ['+','*',None,None,'-','r-','/','r/']
def fa(op,a,b): return f'{b}{op[1]}{a}' if op[0]=='r' else f'{a}{op}{b}'
def x87(i):
    b = bytes(i.bytes); k = 0
    while b[k] in (0x66,0x67,0x26,0x2e,0x36,0x3e,0x64,0x65,0x9b,0xf2,0xf3): k += 1
    o, mr = b[k], b[k+1]; g = (mr>>3)&7; n = mr&7
    if mr < 0xc0:
        A = ea(i, i.operands[0])
        if o in (0xd8,0xda,0xdc,0xde):
            v = {0xd8:f'rf32({A})',0xda:f'(double)(s32)r32({A})',0xdc:f'rf64({A})',0xde:f'(double)(s16)r16({A})'}[o]
            if g in (2,3): return f'fcom(ST(0),{v});' + ('FPOP();' if g==3 else '')
            return f'{{double v={v};ST(0)={fa(ARI[g],"ST(0)","v")};}}'
        t = {(0xd9,0):f'fpush(rf32({A}));',(0xd9,2):f'wf32({A},ST(0));',(0xd9,3):f'wf32({A},ST(0));FPOP();',(0xd9,5):f'c.fcw=r16({A});',(0xd9,7):f'w16({A},c.fcw);',
          (0xd9,4):f'fldenv({A});',(0xd9,6):f'fstenv({A});',
          (0xdb,0):f'fpush((double)(s32)r32({A}));',(0xdb,2):f'w32({A},(u32)f2i32(ST(0)));',(0xdb,3):f'w32({A},(u32)f2i32(ST(0)));FPOP();',(0xdb,5):f'fpush(rf80({A}));',(0xdb,7):f'wf80({A},ST(0));FPOP();',
          (0xdd,0):f'fpush(rf64({A}));',(0xdd,2):f'wf64({A},ST(0));',(0xdd,3):f'wf64({A},ST(0));FPOP();',(0xdd,4):f'frstor({A});',(0xdd,6):f'fsave({A});',(0xdd,7):f'w16({A},fsw());',
          (0xdf,0):f'fpush((double)(s16)r16({A}));',(0xdf,2):f'w16({A},(u16)f2i32(ST(0)));',(0xdf,3):f'w16({A},(u16)f2i32(ST(0)));FPOP();',(0xdf,5):f'fpush((double)(s64)r64({A}));',(0xdf,7):f'w64({A},(u64)f2i64(ST(0)));FPOP();'}.get((o,g))
        if not t: raise Unimpl('x87 mem')
        return t
    if o == 0xd8:
        if g in (2,3): return f'fcom(ST(0),ST({n}));' + ('FPOP();' if g==3 else '')
        return f'ST(0)={fa(ARI[g],"ST(0)",f"ST({n})")};'
    if o in (0xdc,0xde) and g not in (2,3):
        op = {0:'+',1:'*',4:'r-',5:'-',6:'r/',7:'/'}[g]
        return f'ST({n})={fa(op,f"ST({n})","ST(0)")};' + ('FPOP();' if o==0xde else '')
    if o == 0xde and mr == 0xd9 or o == 0xda and mr == 0xe9: return 'fcom(ST(0),ST(1));FPOP();FPOP();'
    if o == 0xdd:
        if g == 0: return ''
        if g in (2,3): return f'ST({n})=ST(0);' + ('FPOP();' if g==3 else '')
        if g in (4,5): return f'fcom(ST(0),ST({n}));' + ('FPOP();' if g==5 else '')
    if o == 0xdf and mr == 0xe0: return 'W16(0,fsw());'
    if o == 0xdb and mr == 0xe2: return ''
    if o == 0xdb and mr == 0xe3: return 'fninit();'
    if o == 0xd9:
        if g == 0: return f'{{double v=ST({n});fpush(v);}}'
        if g == 1: return f'{{double v=ST({n});ST({n})=ST(0);ST(0)=v;}}'
        t = {0xd0:'',0xe0:'ST(0)=-ST(0);',0xe1:'ST(0)=fabs(ST(0));',0xe4:'fcom(ST(0),0.0);',0xe5:'fxam();',0xe8:'fpush(1.0);',0xe9:'fpush(3.3219280948873623);',0xea:'fpush(1.4426950408889634);',0xeb:'fpush(3.141592653589793);',0xec:'fpush(0.3010299956639812);',0xed:'fpush(0.6931471805599453);',0xee:'fpush(0.0);',
         0xf0:'ST(0)=exp2(ST(0))-1.0;',0xf1:'ST(1)=ST(1)*log2(ST(0));FPOP();',0xf2:'ST(0)=tan(ST(0));fpush(1.0);',0xf3:'ST(1)=atan2(ST(1),ST(0));FPOP();',0xf5:'ST(0)=remainder(ST(0),ST(1));c.fc&=~4;',0xf6:'c.top=(c.top-1)&7;',0xf7:'c.top=(c.top+1)&7;',0xf8:'fprem();',0xfa:'ST(0)=sqrt(ST(0));',0xfb:'{double v=ST(0);ST(0)=sin(v);fpush(cos(v));}',0xfc:'ST(0)=fround(ST(0));',0xfd:'ST(0)=ldexp(ST(0),(int)ST(1));',0xfe:'ST(0)=sin(ST(0));',0xff:'ST(0)=cos(ST(0));'}.get(mr)
        if t is not None: return t
    raise Unimpl('x87')
STR = {'movs','stos','lods','scas','cmps'}
PUSH = lambda v: f'{{u32 t={v};c.r[4]-=4;w32(c.r[4],t);}}'
PUSH16 = lambda v: f'{{u16 t={v};c.r[4]-=2;w16(c.r[4],t);}}'
def emit(i, live):
    m = i.mnemonic; o = i.operands; n = len(o); a = i.address
    sz = o[0].size if n else 4
    if m in ('wait','nop','fnop','fwait'): return ''
    if m[0] == 'f': return x87(i)
    parts = m.split(); base = parts[-1]
    if base[:-1] in STR and base[-1] in 'bwd':
        rep = next(({0xf3:1,0xf2:2}[x] for x in bytes(i.bytes)[:-1] if x in (0xf2,0xf3)),0)   # not the mnemonic: capstone drops F2 on movsd
        return f'str_{base[:-1]}({dict(b=1,w=2,d=4)[base[-1]]},{rep});'
    if m == 'mov':
        if o[0].type == X86_OP_REG and rn(i,o[0]) in SEG: return wreg(rn(i,o[0]), f'(u16){rd(i,o[1])}')
        if o[1].type == X86_OP_REG and rn(i,o[1]) in SEG and o[0].type == X86_OP_MEM: return f'w16({ea(i,o[0])},c.seg[{SEG[rn(i,o[1])]}]);'
        if o[0].type == X86_OP_REG and rn(i,o[0]) in RN or o[0].type == X86_OP_MEM: return wr(i,o[0],rd(i,o[1]))
        raise Unimpl(m)
    if m == 'lea': return wr(i,o[0], ('(u16)' if sz==2 else '')+ea(i,o[1]))
    if m in ('movzx','movsx'):
        v = rd(i,o[1]); 
        if m == 'movsx': v = f'({U[sz]})({S[sz]})({S[o[1].size]}){v}'
        return wr(i,o[0],v)
    t = U[sz]; b = sz*8-1
    if m in ('add','sub','cmp','adc','sbb'):
        A,B = rd(i,o[0]), rd(i,o[1],sz)
        s = f'{{{t} a={A},b={B};'
        if m == 'add': s += f'{t} r=a+b;' + setf(live,sz,C='r<a',O=f'(({t})((a^r)&(b^r)))>>{b}')
        elif m in ('sub','cmp'): s += f'{t} r=a-b;' + setf(live,sz,C='a<b',O=f'(({t})((a^b)&(a^r)))>>{b}')
        elif m == 'adc': s += f'u64 q=(u64)a+b+c.cf;{t} r=({t})q;' + setf(live,sz,C=f'(q>>{b+1})&1',O=f'(({t})((a^r)&(b^r)))>>{b}')
        else: s += f'u64 q=(u64)a-b-c.cf;{t} r=({t})q;' + setf(live,sz,C=f'(q>>{b+1})&1',O=f'(({t})((a^b)&(a^r)))>>{b}')
        if m != 'cmp': s += wr(i,o[0],'r')
        return s+'}'
    if m in LOGIC:
        if m in ('xor',) and o[0].type==X86_OP_REG and o[1].type==X86_OP_REG and o[0].reg==o[1].reg:
            return f'{{u32 r=0;{setf(live,sz,C="0",O="0")}{wr(i,o[0],"r")}}}'
        op = {'and':'&','test':'&','or':'|','xor':'^'}[m]
        s = f'{{{t} r={rd(i,o[0])}{op}{rd(i,o[1],sz)};' + setf(live,sz,C='0',O='0')
        if m != 'test': s += wr(i,o[0],'r')
        return s+'}'
    if m in ('inc','dec'):
        s = f'{{{t} a={rd(i,o[0])},r=a{"+" if m=="inc" else "-"}1;' + setf(live,sz,O=f'r==({t})1<<{b}' if m=='inc' else f'a==({t})1<<{b}')
        return s.replace(f'=r==({t})1<<{b}',f'=r==({t})(1u<<{b})').replace(f'=a==({t})1<<{b}',f'=a==({t})(1u<<{b})') + wr(i,o[0],'r')+'}'
    if m == 'neg': return f'{{{t} a={rd(i,o[0])},r=-a;'+setf(live,sz,C='a!=0',O=f'a==({t})(1u<<{b})')+wr(i,o[0],'r')+'}'
    if m == 'not': return wr(i,o[0],f'({t})~{rd(i,o[0])}')
    if m in ('shl','sal','shr','sar'):
        cnt = rd(i,o[1],1) if n > 1 else '1u'
        s = f'{{{t} a={rd(i,o[0])};u32 n=({cnt})&31;if(n){{'
        if m in ('shl','sal'): s += f'u64 q=(u64)a<<n;{t} r=({t})q;'+setf(live,sz,C=f'(q>>{b+1})&1',O=f'((r>>{b})^(q>>{b+1}))&1')
        elif m == 'shr': s += f'{t} r=(u64)a>>n;'+setf(live,sz,C='((u64)a>>(n-1))&1',O=f'a>>{b}')
        else: s += f'{t} r=({t})((s64)({S[sz]})a>>n);'+setf(live,sz,C=f'((s64)({S[sz]})a>>(n-1))&1',O='0')
        return s + wr(i,o[0],'r') + '}}'
    if m in ('rol','ror','rcl','rcr'):
        cnt = rd(i,o[1],1) if n > 1 else '1u'
        return f'{{{t} r={m}{sz*8}({rd(i,o[0])},({cnt})&31);{wr(i,o[0],"r")}}}'
    if m in ('shld','shrd') and sz == 4:
        return f'{{u32 r={m}32({rd(i,o[0])},{rd(i,o[1])},({rd(i,o[2],1)})&31);{wr(i,o[0],"r")}}}'
    if m == 'imul' and n > 1:
        x,y = (o[0],o[1]) if n==2 else (o[1],o[2])
        s = f'{{s64 q=(s64)({S[sz]}){rd(i,x)}*(s64)({S[sz]}){rd(i,y,sz)};{t} r=({t})q;'
        if live & F('CO'): s += f'c.cf=c.of=q!=(s64)({S[sz]})r;'
        return s + wr(i,o[0],'r')+'}'
    if m in ('mul','imul','div','idiv'): return f'{m}{sz*8}({rd(i,o[0])}'+(f',{a:#x}' if 'div' in m else '')+');'
    if m == 'xchg': return f'{{{t} x={rd(i,o[0])},y={rd(i,o[1])};'+(wr(i,o[0],'y')+wr(i,o[1],'x') if o[0].type==X86_OP_MEM or o[1].type!=X86_OP_MEM else wr(i,o[1],'x')+wr(i,o[0],'y'))+'}'
    if m == 'push':
        if o[0].type == X86_OP_REG and rn(i,o[0]) in SEG: return PUSH(rd(i,o[0]))
        return PUSH(rd(i,o[0],4)) if sz == 4 or o[0].type == X86_OP_IMM else PUSH16(rd(i,o[0]))
    if m == 'pop':
        if o[0].type == X86_OP_REG and rn(i,o[0]) in SEG: return f'{{u16 t=r16(c.r[4]);c.r[4]+=4;{wreg(rn(i,o[0]),"t")}}}'
        return f'{{{t} t=r{sz*8}(c.r[4]);c.r[4]+={sz};{wr(i,o[0],"t")}}}'
    if m == 'pushaw': return '{u32 s=c.r[4];for(int k=0;k<8;k++){c.r[4]-=2;w16(c.r[4],(u16)(k==4?s:c.r[k]));}}'
    if m == 'popaw': return '{for(int k=7;k>=0;k--){if(k!=4)c.r[k]=(c.r[k]&0xffff0000u)|r16(c.r[4]);c.r[4]+=2;}}'
    if m == 'pushal': return '{u32 s=c.r[4];for(int k=0;k<8;k++){c.r[4]-=4;w32(c.r[4],k==4?s:c.r[k]);}}'
    if m == 'popal': return '{for(int k=7;k>=0;k--){if(k!=4)c.r[k]=r32(c.r[4]);c.r[4]+=4;}}'
    if m == 'pushfd': return PUSH('getfl()')
    if m == 'pushf': return PUSH16('(u16)getfl()')
    if m == 'popfd': return '{u32 t=r32(c.r[4]);c.r[4]+=4;setfl(t);}POLL_IF();'
    if m == 'popf': return '{u32 t=r16(c.r[4]);c.r[4]+=2;setfl(t);}POLL_IF();'
    if m == 'cwde': return 'c.r[0]=(u32)(s32)(s16)c.r[0];'
    if m == 'cbw': return 'W16(0,(u16)(s16)(s8)c.r[0]);'
    if m == 'cdq': return 'c.r[2]=(u32)((s32)c.r[0]>>31);'
    if m == 'cwd': return 'W16(2,(s16)c.r[0]<0?0xffff:0);'
    if m == 'leave': return 'c.r[4]=c.r[5];c.r[5]=r32(c.r[4]);c.r[4]+=4;'
    if m == 'enter':
        if o[1].imm: raise Unimpl('enter nest')
        return f'c.r[4]-=4;w32(c.r[4],c.r[5]);c.r[5]=c.r[4];c.r[4]-={o[0].imm&0xffff};'
    if m.startswith('set'): return wr(i,o[0],CC[m[3:]]) if m[3:] in CC else (_ for _ in ()).throw(Unimpl(m))
    S1 = {'cld':'c.df=0;','std':'c.df=1;','clc':'c.cf=0;','stc':'c.cf=1;','cmc':'c.cf^=1;','cli':'c.iff=0;','sti':'c.iff=1;POLL_IF();','sahf':'sahf();','lahf':'WH(0,(u8)getfl());','xlatb':'WL(0,r8(c.r[3]+(u8)c.r[0]));','hlt':'hlt();'}
    if m in S1: return S1[m]
    if m == 'int': return f'do_int({o[0].imm&0xff});'
    if m == 'in': return wr(i,o[0],f'({U[o[0].size]})io_in({"(u16)c.r[2]" if o[1].type==X86_OP_REG else rd(i,o[1])},{o[0].size})')
    if m == 'out': return f'io_out({"(u16)c.r[2]" if o[0].type==X86_OP_REG else rd(i,o[0])},{rd(i,o[1])},{o[1].size});'
    if m in ('les','lds','lfs','lgs','lss'): return f'{{u32 e={ea(i,o[1])};u32 t=r32(e);u16 s=r16(e+4);{wr(i,o[0],"t")}setseg({SEG[m[1:]]},s);}}'
    if m == 'lsl': return wr(i,o[0],'0xffffffffu')+'c.zf=1;'
    if m == 'bswap': return wr(i,o[0],f'__builtin_bswap32({rd(i,o[0])})')
    if m == 'btr' and o[0].type==X86_OP_REG: return f'{{u32 n={rd(i,o[1])}&{b};{t} a={rd(i,o[0])};c.cf=(a>>n)&1;'+wr(i,o[0],f'a&~(({t})1<<n)')+'}'
    if m == 'bt' and o[0].type==X86_OP_REG: return f'c.cf=({rd(i,o[0])}>>({rd(i,o[1])}&{b}))&1;'
    raise Unimpl(m)
# ---- pass 2: emit functions
def goto_or_tail(t, body):
    if t in body: return f'goto L{t:x};'
    if t in entries: return f'TAIL(f_{t:x});'
    return f'TAILD({t:#x}u);'
unimpl = {}
def gen(entry):
    body = {}; st = [entry]; tgt = set()
    while st:
        a = st.pop()
        while a not in body:
            if a != entry and a in entries: break
            i = dec(a)
            if not i: break
            body[a] = i; nx = []
            if (ISJ(i) or is_loop(i)) and not ISC(i):
                op = i.operands[0]
                T = [imm(op)] if op.type == X86_OP_IMM else table_of(i)
                for x in T:
                    tgt.add(x)
                    if x != entry and x in entries: continue
                    st.append(x)
            if enders(i): break
            a += i.size
    order = sorted(body)
    # flag liveness (backward dataflow)
    succ = {}; rw = {a: flagrw(body[a]) for a in order}
    for a in order:
        i = body[a]; s = []
        if enders(i) or (ISJ(i) or is_loop(i)):
            op = i.operands[0] if i.operands else None
            if (ISJ(i) or is_loop(i)):
                s += [imm(op)] if op.type == X86_OP_IMM else table_of(i) or [None]
            if i.mnemonic in ('ret','retf','iretd','iret'): s = [None]
            if not enders(i): s.append(a+i.size)
        else: s = [a+i.size]
        succ[a] = s
    livein = {a: NONE for a in order}; liveout = {}; ch = True
    while ch:
        ch = False
        for a in reversed(order):
            lo = NONE
            for s in succ[a]: lo = lo | (livein[s] if s in livein else ALL)
            liveout[a] = lo; rds, kil = rw[a]; li = rds | (lo - kil)
            if li != livein[a]: livein[a] = li; ch = True
    labels = {t for t in tgt if t in body} | {t for t in EXTRA_LABELS if t in body}
    for k,a in enumerate(order):
        i = body[a]
        if not enders(i):
            nx = a+i.size
            if nx in body and (k+1 >= len(order) or order[k+1] != nx): labels.add(nx)
    if order[0] != entry: labels.add(entry)
    w = [f'void f_{entry:x}(void){{ENTER({entry:#x});{HOOKS.get(entry,"")}']
    if order[0] != entry: w.append(f'goto L{entry:x};')
    for k,a in enumerate(order):
        i = body[a]; m = i.mnemonic; nx = a+i.size; op = i.operands
        if a in labels: w.append(f'L{a:x}:;')
        def jump(t): return ('POLL();' if t <= a and t in body else '') + goto_or_tail(t, body)
        try:
            if ISC(i):
                if op[0].type == X86_OP_IMM:
                    t = imm(op[0]); s = f'CALL(f_{t:x},{nx:#x}u);' if t in entries else f'CALLD({t:#x}u,{nx:#x}u);'
                elif op[0].size == 6: s = f'{{u32 e={ea(i,op[0])};CALLF(r32(e),{nx:#x}u);}}'
                elif op[0].size != 4: raise Unimpl('call16')
                else: s = f'CALLD({rd(i,op[0])},{nx:#x}u);'
            elif m == 'jmp':
                if op[0].type == X86_OP_IMM: s = jump(imm(op[0]))
                elif op[0].size == 6: s = f'{{u32 e={ea(i,op[0])};TAILD(r32(e));}}'
                else:
                    T = sorted(set(x for x in table_of(i)))
                    s = f'{{u32 t={rd(i,op[0])};'
                    if T: s += 'POLL();switch(t){' + ''.join(f'case {x:#x}u:{goto_or_tail(x,body)}' for x in T) + '}'
                    s += 'TAILD(t);}'
            elif m in ('jecxz','jcxz'): s = f'if(c.r[1]==0){{{jump(imm(op[0]))}}}'
            elif is_loop(i):
                x = {'loop':'','loope':'&&c.zf','loopne':'&&!c.zf'}[m]
                s = f'if(--c.r[1]!=0{x}){{{jump(imm(op[0]))}}}'
            elif ISJ(i) and m[1:] in CC: s = f'if({CC[m[1:]]}){{{jump(imm(op[0]))}}}'
            elif m == 'ret': s = f'RET({4+(op[0].imm if op else 0)});'
            elif m == 'retf': s = f'RET({8+(op[0].imm if op else 0)});'
            elif m == 'iretd': s = 'IRET();'
            elif ISJ(i) or m in ('iret','ljmp','lcall'): raise Unimpl(m)
            else: s = emit(i, liveout[a])
            if a in PATCHES: s = PATCHES[a](s)
            for x, y in REMAP: s = s.replace(x, y)
        except (Unimpl, KeyError) as e:
            unimpl[a] = f'{m} {i.op_str} [{e}]'; s = f'TRAP({a:#x});'
        w.append(s)
        if not enders(i) and (k+1 >= len(order) or order[k+1] != nx): w.append(goto_or_tail(nx, body))
    w.append('}')
    return '\n'.join(w), len(order)
os.makedirs(out, exist_ok=True); NF = 4 if MOVIE else 16
old = {f for f in os.listdir(out) if f.startswith(MOD) and f.endswith(('.c','.h'))}
def save(name, data):      # an unchanged file keeps its date, so it is not compiled again
    p = os.path.join(out, name); data = data.encode() if isinstance(data, str) else data; old.discard(name)
    if not os.path.exists(p) or open(p,'rb').read() != data:
        with open(p,'wb') as f: f.write(data)
es = sorted(entries); chunks = [['#include "cpu.h"\n#include "funcs.h"'] for _ in range(NF)]; tot = 0
for k,e in enumerate(es):
    s,n = gen(e); tot += n; chunks[k*NF//len(es)].append(s)
import re
def named(t): return re.sub(r'\bf_(?=[0-9a-f]+\b)', PRE, t)
for k,ch in enumerate(chunks): save(f'{MOD}{k:02d}.c', named('\n'.join(ch)).replace('"funcs.h"',f'"{MOD}_funcs.h"'))
save(f'{MOD}_funcs.h', named('\n'.join(f'void f_{e:x}(void);' for e in es)+'\n'))
save(f'{MOD}_table.c', named(f'#include "cpu.h"\n#include "{MOD}_funcs.h"\nstatic const struct fent t[]={{'+','.join(f'{{{e:#x},f_{e:x}}}' for e in es)+'};\n')
    + f'const struct module mod_{MOD}={{t,{len(es)},{CB:#x},{CE:#x},{L.entry:#x},{L.esp:#x},"gen/{MOD}.bin"}};\n')
# image: relocated initial memory, loaded at run time from the user's own EXE
import struct
save(f'{MOD}.bin', b''.join(struct.pack('<II',o['base'],len(o['mem']))+bytes(o['mem']) for o in L.objs))
for f in old: os.remove(os.path.join(out,f))
print('functions',len(es),'insns',tot,'unimpl',len(unimpl))
for a,v in sorted(unimpl.items())[:60]: print(hex(a),v)
