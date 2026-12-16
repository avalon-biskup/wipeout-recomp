#!/usr/bin/env python3
"""Dump LE/LX header, objects and fixup statistics. usage: le_info.py file.exe"""
import sys, struct
from collections import Counter
d = open(sys.argv[1],'rb').read()
u16=lambda o:struct.unpack_from('<H',d,o)[0]; u32=lambda o:struct.unpack_from('<I',d,o)[0]
h=u32(0x3c); print('lfanew',hex(h), d[h:h+2])
# A bound stub can precede the real module: scan for other MZ/LE headers
import re
for m in re.finditer(rb'(LE|LX)\0\0\0\0\0\0',d): print('LE sig at',hex(m.start()))
if d[h:h+2] not in (b'LE',b'LX'):
    for m in re.finditer(rb'LE\0\0\0\0\0\0',d):
        if u16(m.start()+8) in (2,3): h=m.start(); break
# object/page tables are header-relative; data pages offset is file-relative (to the MZ of the module)
base=0
names='sig order level cpu os modver flags npages eip_obj eip esp_obj esp pagesize lastpage fixsz fixck ldsz ldck objoff nobj pmap iter rsrc nrsrc resname entry dir ndir fpt frt impmod nimp improc chk datapages npreload'
fields=[u16(h),0]
H={'cpu':u16(h+8),'os':u16(h+10),'flags':u32(h+16),'npages':u32(h+20),'eip_obj':u32(h+24),'eip':u32(h+28),'esp_obj':u32(h+32),'esp':u32(h+36),'pagesize':u32(h+40),'lastpage':u32(h+44),'objoff':u32(h+64),'nobj':u32(h+68),'pmap':u32(h+72),'fpt':u32(h+0x68),'frt':u32(h+0x6c),'nimp':u32(h+0x74),'datapages':u32(h+0x80),'debugoff':u32(h+0x98),'debuglen':u32(h+0x9c)}
print({k:hex(v) for k,v in H.items()})
for i in range(H['nobj']):
    o=h+H['objoff']+24*i; vs,ba,fl,pi,pc,_=struct.unpack_from('<6I',d,o)
    print(f'obj{i+1} base={ba:#x} vsize={vs:#x} flags={fl:#x} ({"R" if fl&1 else ""}{"W" if fl&2 else ""}{"X" if fl&4 else ""}{" BIG" if fl&0x2000 else ""}) pages {pi}..{pi+pc-1}')
fpt=h+H['fpt']; frt=h+H['frt']; st=Counter(); tg=Counter(); bad=0
for pg in range(H['npages']):
    a,b=u32(fpt+4*pg),u32(fpt+4*pg+4); p=frt+a; e=frt+b
    while p<e:
        s,f=d[p],d[p+1]; p+=2
        if s&0x20: cnt=d[p]; p+=1
        else: cnt=1; p+=2
        if f&3: bad+=1; break
        ob=d[p] if not f&0x40 else u16(p); p+=2 if f&0x40 else 1
        if (s&0xf)!=2: p+=4 if f&0x10 else 2
        if s&0x20: p+=2*cnt
        st[(hex(s&0xf),hex(f))]+=cnt; tg[ob]+=cnt
print('fixups by (type,flags)',dict(st),'by target obj',dict(tg),'unparsed pages',bad)
last=H['datapages']+(H['npages']-1)*H['pagesize']+H['lastpage']
print('end of pages',hex(last),'file size',hex(len(d)),'overlay/debug bytes',len(d)-last); print('tail',d[-64:])
