"""Pack the icon PNGs into a Windows .ico."""
import sys,struct
d,out=sys.argv[1:]; n=[(16,'16x16'),(32,'32x32'),(64,'32x32@2x'),(128,'128x128'),(256,'256x256')]
b=[(s,open(f'{d}/icon_{f}.png','rb').read()) for s,f in n]; off=6+16*len(b)
h=struct.pack('<HHH',0,1,len(b))
for s,x in b: h+=struct.pack('<BBBBHHII',s%256,s%256,0,0,1,32,len(x),off); off+=len(x)
open(out,'wb').write(h+b''.join(x for _,x in b))
