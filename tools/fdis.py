"""usage: fdis.py ins.pkl start end -- print surveyed (recursive-descent) instructions"""
import sys,pickle
ins=pickle.load(open(sys.argv[1],'rb')); s,e=int(sys.argv[2],16),int(sys.argv[3],16)
for a in sorted(ins):
    if s<=a<e: print(f'{a:x}',ins[a][0],ins[a][1])
