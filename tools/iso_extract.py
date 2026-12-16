#!/usr/bin/env python3
"""List/extract the ISO9660 data track of a raw 2352-byte/sector BIN image.
usage: iso_extract.py image.bin [outdir]   (no outdir = list only)"""
import sys, os, struct
f = open(sys.argv[1], 'rb'); out = sys.argv[2] if len(sys.argv) > 2 else None
f.seek(15); mode = f.read(1)[0]; OFF = 24 if mode == 2 else 16
def rd(lba, size):
    b = bytearray()
    for s in range(lba, lba + (size + 2047)//2048):
        f.seek(s*2352 + OFF); b += f.read(2048)
    return bytes(b[:size])
def walk(lba, size, path, depth=0):
    if depth > 16: return
    d = rd(lba, size); p = 0
    while p < len(d):
        n = d[p]
        if n == 0: p = (p//2048 + 1)*2048; continue
        r = d[p:p+n]; p += n
        l, s = struct.unpack_from('<I', r, 2)[0], struct.unpack_from('<I', r, 10)[0]
        name = r[33:33+r[32]]
        if name in (b'\0', b'\1'): continue
        name = name.decode('latin1').split(';')[0]
        if '/' in name or name in ('..', '.'): print('skip bad name', name); continue
        full = path + '/' + name
        if r[25] & 2: walk(l, s, full, depth+1)
        else:
            print(f'{s:10d} lba={l:6d} {full}')
            if out:
                o = out + full; os.makedirs(os.path.dirname(o), exist_ok=True)
                open(o, 'wb').write(rd(l, s))
pvd = rd(16, 2048); assert pvd[1:6] == b'CD001', pvd[:8]
print('mode', mode, 'volume', pvd[40:72].decode('latin1').strip(), 'created', pvd[813:829])
walk(struct.unpack_from('<I', pvd, 158)[0], struct.unpack_from('<I', pvd, 166)[0], '')
