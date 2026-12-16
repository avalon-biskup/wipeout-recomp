"""usage: dis.py exe start n  -- linear disassembly with fixups/strings annotated"""
import sys; sys.path.insert(0,sys.path[0]); from le import LE
from capstone import *
L=LE(sys.argv[1]); md=Cs(CS_ARCH_X86,CS_MODE_32); md.skipdata=True; a=int(sys.argv[2],16); n=int(sys.argv[3])
for i in md.disasm(L.read(a,n*8),a):
    if n<=0: break
    n-=1; note=''
    for q in range(i.address,i.address+i.size):
        if q in L.fix:
            t=L.fix[q]; o=L.obj_of(t); note=f' ; ->obj{o}'
            if o and o!=1:
                s=L.read(t,40).split(b'\0')[0]
                if len(s)>3 and all(32<=c<127 or c in(10,13) for c in s): note+=' '+repr(s.decode())
    print(f'{i.address:x} {i.bytes.hex():16s} {i.mnemonic} {i.op_str}{note}')
