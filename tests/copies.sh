#!/bin/zsh
# tests/copies.sh DIR: right and wrong copies of the games in DIR, for the launcher tests: good-* must be taken as Wipeout, 2097-*, xl-* and ati-* as those games, bad-* refused.
# With REDUMP (local.sh) set to a folder of Redump's zips, these are tried too.
set -e; o=${1:A}; cd "${0:A:h:h}"; source tools/common.sh; b=$DISC/WipeO.bin q=$DISC/WipeO.cue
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
# the later games: an installed folder, the same zipped, one that lacks what stays on the CD, and an .iso without music
[[ -d $REDUMP ]] || exit 0
mkdir $o/t; unzip -q "$REDUMP/WipEout 2097 (Europe).zip" '*Track 01).bin' -d $o/t; python3 -I tools/iso_extract.py $o/t/*.bin $o/2097-installed/Games/Wipeout >/dev/null
rm $o/2097-installed/Games/Wipeout/*.SWP; (cd $o/2097-installed; zip -qr ../2097-installed.zip Games); mkdir $o/bad-small; cp $o/2097-installed/Games/Wipeout/D3D.EXE $o/bad-small/
python3 - $o/t/*.bin $o/2097-plain.iso <<'P2'
import sys
f=open(sys.argv[1],'rb'); o=open(sys.argv[2],'wb')
while r:=f.read(2352): o.write(r[24:2072])
P2
rm -r $o/t
for f in $REDUMP/*.zip; do n=${f:t}; case $n in *Wip3out*) k=bad-;; *ATI*) k=ati-;; *2097*) k=2097-;; *XL*) k=xl-;; *) k=good-;; esac; ln -s $f "$o/$k$n"; done
