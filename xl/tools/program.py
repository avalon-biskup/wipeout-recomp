#!/usr/bin/env python3
"""Take the game's program out of a disc of Wipeout 2097 or XL, or of the ATI edition.  usage: program.py DISC OUT [WIPEOUT/WIPEOUT.EXE]   (DISC: a Redump .zip, the .bin of track 1, or an .iso)"""
import struct, sys, zipfile
src, out = sys.argv[1:3]; path = (sys.argv[3] if len(sys.argv) > 3 else 'D3D.EXE').encode().split(b'/')
if src.lower().endswith('.zip'):
    z = zipfile.ZipFile(src); names = sorted(n for n in z.namelist() if n.lower().endswith(('.bin', '.iso'))); f = z.open(names[0]); src = names[0]
else: f = open(src, 'rb')
plain = src.lower().endswith('.iso')
def read(sector, size):
    data = b''
    for s in range(sector, sector + (size + 2047)//2048):
        f.seek(s*(2048 if plain else 2352)); raw = f.read(2048 if plain else 2352); h = 0 if plain else 24 if raw[15] == 2 else 16; data += raw[h:h + 2048]
    return data[:size]
at, size = struct.unpack_from('<I', (v := read(16, 2048)), 158)[0], struct.unpack_from('<I', v, 166)[0]
assert v[1:6] == b'CD001', 'not a CD-ROM image'
for name in path:
    d = read(at, size); p = 0
    while p < len(d):
        n = d[p]
        if not n: p = (p//2048 + 1)*2048; continue
        r = d[p:p + n]; p += n
        if r[33:33 + r[32]].split(b';')[0].upper() == name: at, size = struct.unpack_from('<I', r, 2)[0], struct.unpack_from('<I', r, 10)[0]; break
    else: sys.exit(f'no {name.decode()} on this disc')
open(out, 'wb').write(read(at, size))
