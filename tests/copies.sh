#!/bin/zsh
# tests/copies.sh DIR: right and wrong copies of the game in DIR, for the launcher tests: good-* must be taken, bad-* refused.
set -e; o=${1:A}; cd "${0:A:h:h}"; source tools/common.sh; b=$PWD/CD/WipeO.bin q=$PWD/CD/WipeO.cue
mkdir -p $o/{good-installed/WIPEOUT/cd,bad-files,bad-empty,bad-truncated,notes,redump,zip/eXoDOS/WipEout}
cp -c $b $q $o/good-installed/WIPEOUT/cd/; cp -c $b $q $o/zip/eXoDOS/WipEout/; (cd $o/zip; zip -q0r "$o/good exodos (1995).zip" eXoDOS)
cp $FILES/WIPEGAME.EXE $o/bad-files/; echo hi > $o/notes/a.txt; (cd $o/notes; zip -q ../bad-notes.zip a.txt); echo junk > $o/bad-junk.zip
head -c 9000000 $b > $o/bad-truncated/WipeO.bin; cp $q $o/bad-truncated/
python3 - $b $o $FILES/WIPEGAME.EXE <<'P'
import sys
b,o,exe=sys.argv[1:]; n=25851; f=open(b,'rb')
d=f.read(n*2352); open(o+'/bad-data.iso','wb').write(b''.join(d[i*2352+16:i*2352+2064] for i in range(n)))
e=open(exe,'rb').read(); x=bytearray(d); k=next(k for k in range(1<<20,len(e),2048) if len(set(e[k:k+600]))>90); j=x.find(e[k:k+600]); assert j>0; x[j]^=1; open(o+'/bad-other.bin','wb').write(x); open(o+'/bad-other.cue','w').write('FILE "bad-other.bin" BINARY\n TRACK 01 MODE1/2352\n INDEX 01 00:00:00\n')
# one file a track, as Redump has them
c=[int(m)*4500+int(s)*75+int(r) for m,s,r in (l.split()[2].split(':') for l in open(b[:-3]+'cue') if 'INDEX' in l)]; import os; c.append(os.path.getsize(b)//2352); q=''
for t in range(len(c)-1):
    f.seek(c[t]*2352); open(f'{o}/redump/Track {t+1}.bin','wb').write(f.read((c[t+1]-c[t])*2352)); q+=f'FILE "Track {t+1}.bin" BINARY\r\n  TRACK {t+1:02d} {"AUDIO" if t else "MODE1/2352"}\r\n    INDEX 01 00:00:00\r\n'
open(o+'/redump/Wipeout.cue','w',newline='').write(q)
P
mv $o/redump $o/good-redump
rm -r $o/zip $o/notes
