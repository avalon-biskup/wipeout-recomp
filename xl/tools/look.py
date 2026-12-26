"""look.py EXE start [end|-f] : disassemble a range, or the whole function (-f); imports are named.  look.py EXE -x ADDR : who refers to it.  -i NAME : who calls an import."""
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from analyze import *
import pickle, hashlib, re
exe = sys.argv[1]; pe = PE(exe, 'ati' in os.path.basename(exe))
def load():
    c = os.path.expanduser('~/Library/Caches/wipeout-recomp/an_'+hashlib.sha1(open(exe,'rb').read()).hexdigest()[:10])
    if os.path.exists(c): return pickle.load(open(c,'rb'))
    A = Analyzer(pe).analyze(); d = {a: [(i.address, i.size, i.mnemonic, i.op_str) for _, i in sorted(f.insns.items())] for a, f in A.funcs.items()}
    pickle.dump(d, open(c,'wb')); return d
def show(a, sz, mn, op):
    t = ''
    for h in re.findall(r'0x[0-9a-f]{6}\b', op):
        v = int(h, 16)
        if v in pe.imports: t += ' ; '+pe.imports[v][1]
        elif pe.tend <= v < pe.base+pe.size:
            s = bytes(pe.img[v-pe.base:v-pe.base+50]).split(b'\0')[0]
            if len(s) > 3 and all(32 <= x < 127 or x in (10, 13) for x in s): t += ' ; '+repr(s.decode())
    print(f'{a:x} {mn} {op}{t}')
if sys.argv[2] in ('-x', '-i'):
    k = sys.argv[3]
    if sys.argv[2] == '-i': k = '%x' % next(a for a, (d, n) in pe.imports.items() if n == k)
    for f, L in load().items():
        for x in L:
            if re.search(r'0x'+k+r'\b', x[3]): print(f'[{f:x}]', end=' '); show(*x)
elif len(sys.argv) > 3 and sys.argv[3] == '-f':
    for x in load()[int(sys.argv[2], 16)]: show(*x)
else:
    a = int(sys.argv[2], 16); e = int(sys.argv[3], 16) if len(sys.argv) > 3 else a+80
    md = Cs(CS_ARCH_X86, CS_MODE_32)
    for i in md.disasm(bytes(pe.img[a-pe.base:e-pe.base]), a): show(i.address, i.size, i.mnemonic, i.op_str)
