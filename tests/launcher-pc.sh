#!/bin/zsh
# tests/launcher-pc.sh linux|windows OUT: the launcher's checks and a race started through it, unseen and mute, in a program folder of its own in OUT.
# linux: Docker as for linux.sh; OUT must be a folder it can see (on a Mac: in your home folder). windows: win.sh first; needs CrossOver.
set -e; o=${2:A}; cd "${0:A:h:h}"; source tools/common.sh; [[ ! -e $o ]] || { echo "$o exists already"; exit 1; }
mkdir -p $o; tests/copies.sh $o/in; script(){ printf '3000 down Return\n3100 up Return\n12000 shot %s/a.bmp\n20000 shot %s/b.bmp\n21000 quit x\n' $1 $1 > $o/script; }
if [[ $1 == linux ]]; then
  script /o; ./linux.sh test; docker run --rm -i --network none --platform linux/amd64 -v $o:/o -v $FILES:/files:ro wipeout-linux bash -c 'set -e; cd /tmp; cat > t.tar; cmake -E tar xf t.tar; cp -r /o/in "/tmp/Été à deux"
    export HOME=/tmp/home XDG_RUNTIME_DIR=/tmp SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy WIPEOUT_ARGS="--drive|3,0,2|--script|/o/script"; mkdir $HOME; exec AppDir/usr/bin/launcher-test /o "/tmp/Été à deux" /files /o/in/good-installed/WIPEOUT/cd/WipeO.bin' < $WORK/linux/test.tar
else
  d="$o/Wipeout à deux"; ditto "$WORK/package/Wipeout for Windows" $d; cp $WORK/win-launcher/launcher-test.exe $d/; script "Z:$o"
  CX=${CROSSOVER:-/Applications/CrossOver.app}/Contents/SharedSupport/CrossOver; export CX_ROOT=$CX WINEPREFIX=$o/wine WINEDEBUG=-all WINEDLLOVERRIDES="mscoree,mshtml=;winemenubuilder.exe=d"; mkdir $WINEPREFIX
  for i in Graphics:null Audio:; do $CX/bin/wineloader reg add 'HKCU\Software\Wine\Drivers' /v ${i%%:*} /d "${i#*:}" /f >/dev/null 2>&1; done     # no windows on the screen, no sound
  WIPEOUT_ARGS="--drive|3,0,2|--script|Z:$o/script" $CX/bin/wineloader "$d/launcher-test.exe" "Z:$o" "Z:$o/in" "Z:$FILES" "Z:$PWD/CD/WipeO.bin"
fi
