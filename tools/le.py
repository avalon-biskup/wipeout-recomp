"""LE loader: flat, relocated image. BIAS keeps the program clear of low 1MB (VGA/BIOS)."""
import struct
BIAS=0x100000
class LE:
    def __init__(s,path,bias=BIAS):
        d=s.d=open(path,'rb').read(); u16=lambda o:struct.unpack_from('<H',d,o)[0]; u32=lambda o:struct.unpack_from('<I',d,o)[0]
        h=u32(0x3c); assert d[h:h+2]==b'LE'
        np,ps,lp=u32(h+20),u32(h+40),u32(h+44); oo,no,fpt,frt,dp=h+u32(h+64),u32(h+68),h+u32(h+0x68),h+u32(h+0x6c),u32(h+0x80)
        s.objs=[]
        for i in range(no):
            vs,ba,fl,pi,pc,_=struct.unpack_from('<6I',d,oo+24*i); s.objs.append(dict(base=ba+bias,size=vs,flags=fl,pi=pi,pc=pc,mem=bytearray((vs+ps-1)//ps*ps)))
        s.entry=s.objs[u32(h+24)-1]['base']+u32(h+28); s.esp=s.objs[u32(h+32)-1]['base']+u32(h+36)
        s.fix={}   # src addr -> target addr (32-bit offset fixups)
        s.selfix={}
        for o in s.objs:
            for k in range(o['pc']):
                pg=o['pi']-1+k; n=lp if pg==np-1 else ps
                o['mem'][k*ps:k*ps+n]=d[dp+pg*ps:dp+pg*ps+n]
        for o in s.objs:
            for k in range(o['pc']):
                pg=o['pi']-1+k; p,e=frt+u32(fpt+4*pg),frt+u32(fpt+4*pg+4)
                while p<e:
                    t,f=d[p],d[p+1]; p+=2
                    if t&0x20: cnt=d[p];p+=1;srcs=None
                    else: srcs=[struct.unpack_from('<h',d,p)[0]];p+=2
                    ob=d[p];p+=1; off=0
                    if t&0xf!=2:
                        if f&0x10: off=u32(p);p+=4
                        else: off=u16(p);p+=2
                    if t&0x20: srcs=[struct.unpack_from('<h',d,p+2*i)[0] for i in range(cnt)];p+=2*cnt
                    for so in srcs:
                        a=o['base']+k*ps+so; ta=s.objs[ob-1]['base']+off
                        if t&0xf==7: s.fix[a]=ta; 
                        else: s.selfix[a]=(ob,t)
                        if t&0xf==7:
                            for j,b in enumerate(struct.pack('<I',ta)):
                                q=k*ps+so+j
                                if 0<=q<len(o['mem']): o['mem'][q]=b
    def obj_of(s,a):
        for i,o in enumerate(s.objs):
            if o['base']<=a<o['base']+o['size']: return i+1
    def read(s,a,n):
        i=s.obj_of(a); o=s.objs[i-1]; return bytes(o['mem'][a-o['base']:a-o['base']+n])
