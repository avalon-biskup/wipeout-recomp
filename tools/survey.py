import sys; sys.path.insert(0,sys.path[0]); from le import LE
from capstone import *; from capstone.x86 import *
from collections import Counter,defaultdict
L=LE(sys.argv[1]); md=Cs(CS_ARCH_X86,CS_MODE_32); md.detail=True
cb=L.objs[0]['base']; code=bytes(L.objs[0]['mem']); ce=cb+L.objs[0]['size']
print('selfix',{hex(a):v for a,v in L.selfix.items()})
ins={}; bad=[]; indc=[]
datatgt=set(); work=[L.entry]
for a,t in L.fix.items():
    if L.obj_of(t)==1: datatgt.add((a,t))
tabs=set()
def decode(start):
    st=[start]
    while st:
        a=st.pop()
        while cb<=a<ce and a not in ins:
            i=next(md.disasm(code[a-cb:a-cb+16],a,1),None)
            if i is None: bad.append(a); break
            ins[a]=i; m=i.mnemonic; g=i.groups
            op=i.operands
            if CS_GRP_JUMP in g or CS_GRP_CALL in g:
                if op[0].type==X86_OP_IMM: st.append(op[0].imm&0xffffffff)
                else:
                    indc.append(a)
                    if m=='jmp' and op[0].type==X86_OP_MEM and op[0].mem.index:
                        t=op[0].mem.disp&0xffffffff
                        if L.obj_of(t):
                            while t in L.fix and L.obj_of(L.fix[t])==1: st.append(L.fix[t]); tabs.add(t); t+=4
                if m=='jmp' or m=='ljmp': break
            if m.startswith(('ret','iret')): break
            a+=i.size
decode(L.entry)
# code-object pointers found in instructions (imm) or data
def fixsrc(): return sorted(L.fix.items())
for rnd in range(4):
    n=len(ins); imm={}
    for a,t in fixsrc():
        if L.obj_of(t)==1 and t not in ins:
            if a in tabs: continue
            decode(t) if L.obj_of(a)!=1 else None
    for a,i in list(ins.items()):
        for q in range(a,a+i.size):
            if q in L.fix and L.obj_of(L.fix[q])==1:
                t=L.fix[q]
                if any(o.type==X86_OP_IMM and (o.imm&0xffffffff)==t for o in i.operands): decode(t)
    print('round',rnd,len(ins))
    if len(ins)==n: break
cov=bytearray(ce-cb)
for a,i in ins.items():
    for q in range(a,min(a+i.size,ce)): cov[q-cb]+=1
print('insns',len(ins),'covered',sum(1 for c in cov if c),'of',len(cov),'overlap bytes',sum(1 for c in cov if c>1),'bad',[hex(x) for x in bad][:20])
print('indirect', Counter((ins[a].mnemonic,ins[a].op_str if 'ptr' not in ins[a].op_str else 'mem') for a in indc).most_common(20))
smc=[]
for a,i in ins.items():
    for o in i.operands:
        if o.type==X86_OP_MEM and L.obj_of(o.mem.disp&0xffffffff)==1:
            smc.append((a,i.mnemonic+' '+i.op_str,bool(o.access&CS_AC_WRITE)))
print('mem refs into code: ',len(smc),'writes',sum(x[2] for x in smc))
for x in [x for x in smc if x[2]][:40]: print('  SMC?',hex(x[0]),x[1], 'target is code:', )
W=[x for x in smc if x[2]]
print('--ints/ports/special')
for a in sorted(ins):
    i=ins[a]
    if i.mnemonic in('int','in','out','insb','outsb','cli','sti','hlt','retf','iretd','iret','lcall','ljmp','lds','les','lgs','lfs','lss','into','int3') or (i.mnemonic=='mov' and any(o.type==X86_OP_REG and o.reg in (X86_REG_DS,X86_REG_ES,X86_REG_FS,X86_REG_GS,X86_REG_SS) for o in i.operands)): print(hex(a),i.mnemonic,i.op_str)
print('--mnemonics',Counter(i.mnemonic for i in ins.values()).most_common())
un=[];q=0
while q<len(cov):
    if not cov[q]:
        e=q
        while e<len(cov) and not cov[e]: e+=1
        if e-q>=32: un.append((e-q,hex(cb+q)))
        q=e
    else:q+=1
print('--uncovered',sum(u[0] for u in un),sorted(un,reverse=True)[:40])
import pickle; pickle.dump({a:(i.mnemonic,i.op_str,i.size) for a,i in ins.items()},open(sys.argv[2],'wb'))
