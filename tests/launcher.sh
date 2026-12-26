#!/bin/zsh
# tests/launcher.sh APP OUT: checks the launcher unseen and mute in a copy of APP, with a home folder of its own in OUT.
set -e; app=${1:A} o=${2:A}; cd "${0:A:h:h}"; source tools/common.sh
[[ ! -e $o ]] || { echo "$o exists already"; exit 1; }; mkdir -p $o/home/Library
ditto $app $o/Wipeout.app; b=$PWD/CD/WipeO.bin
xcrun swiftc -D LAUNCHER_TEST -swift-version 5 -parse-as-library -target arm64-apple-macos15.0 launcher/*.swift tests/launcher.swift -o $o/Wipeout.app/Contents/MacOS/test
tests/copies.sh $o/in
printf '3000 down Return\n3100 up Return\n12000 shot %s/a.bmp\n20000 shot %s/b.bmp\n20500 mshot %s/m.bmp\n21000 quit x\n' $o $o $o > $o/script
HOME=$o/home CFFIXED_USER_HOME=$o/home WIPEOUT_MFX_OFFSCREEN=1 SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy WIPEOUT_ARGS="--drive 3,0,2 --script $o/script" $o/Wipeout.app/Contents/MacOS/test $o $o/in $FILES $b
