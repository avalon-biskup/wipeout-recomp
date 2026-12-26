#!/bin/zsh
# tests/launcher.sh APP OUT: checks the launcher unseen and mute in a copy of APP, with a home folder of its own in OUT.
set -e; app=${1:A} o=${2:A}; cd "${0:A:h:h}"; source tools/common.sh
[[ ! -e $o ]] || { echo "$o exists already"; exit 1; }; mkdir -p $o/home/Library
mkdir -p $o/shots; ditto $app $o/Wipeout.app; b=$DISC/WipeO.bin
xcrun swiftc -D LAUNCHER_TEST -swift-version 5 -parse-as-library -target arm64-apple-macos15.0 launcher/*.swift tests/launcher.swift -o $o/Wipeout.app/Contents/MacOS/test
tests/copies.sh $o/in
cat > $o/script-xl <<S
7000 key Return
9000 key Return
11000 key Return
17000 key S 4000
10000 shot $o/xl-a.bmp
20000 shot $o/xl-b.bmp
20500 quit
S
sort -n $o/script-xl -o $o/script-xl
printf '9000 key Return\n11000 key Return\n13000 key Return\n15000 key Return\n17000 key Return\n19000 shot %s/ati-a.bmp\n19500 key Return\n25000 key Left_Ctrl 9000\n33000 shot %s/ati-b.bmp\n34000 quit\n' $o $o > $o/script-ati
printf '3000 down Return\n3100 up Return\n12000 shot %s/a.bmp\n20000 shot %s/b.bmp\n20500 mshot %s/m.bmp\n21000 quit x\n' $o $o $o > $o/script
HOME=$o/home CFFIXED_USER_HOME=$o/home WIPEOUT_MFX_OFFSCREEN=1 SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy WIPEOUT_ARGS="--drive 3,0,2 --script $o/script" $o/Wipeout.app/Contents/MacOS/test $o $o/in $FILES $b
