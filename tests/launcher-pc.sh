#!/bin/zsh
# tests/launcher-pc.sh linux|windows OUT: the launcher's checks and a race started through it, unseen and mute, in a program folder of its own in OUT.
# linux: Docker as for linux.sh; OUT must be a folder it can see (on a Mac: in your home folder). windows: win.sh first; needs CrossOver.
set -e; o=${2:A}; cd "${0:A:h:h}"; source tools/common.sh; [[ ! -e $o ]] || { echo "$o exists already"; exit 1; }
mkdir -p $o; tests/copies.sh $o/in; script(){ printf '3000 down Return\n3100 up Return\n12000 shot %s/a.bmp\n20000 shot %s/b.bmp\n21000 quit x\n' $1 $1 > $o/script
  printf '7000 key Return\n9000 key Return\n10000 shot %s/xl-a.bmp\n11000 key Return\n17000 key S 4000\n20000 shot %s/xl-b.bmp\n20500 quit\n' $1 $1 > $o/script-xl
  printf '9000 key Return\n11000 key Return\n13000 key Return\n15000 key Return\n17000 key Return\n19000 shot %s/ati-a.bmp\n19500 key Return\n25000 key Left_Ctrl 9000\n33000 shot %s/ati-b.bmp\n34000 quit\n' $1 $1 > $o/script-ati; }
if [[ $1 == linux ]]; then
  for f in $o/in/*.zip(N@); do [[ $f == *"(Alt"* ]] && rm $f || { cp -L $f $f.new; mv $f.new $f; }; done     # Docker cannot follow the links
  script /o; for f in $o/script-*; do awk '{$1 *= 3; if ($2 == "key" && $4) $4 *= 3; print}' $f > $f.new; mv $f.new $f; done     # emulated, the later games are slow
  ./linux.sh test; docker run --rm -i --network none --platform linux/amd64 -v $o:/o -v $FILES:/files:ro wipeout-linux bash -c 'set -e; cd /tmp; cat > t.tar; cmake -E tar xf t.tar; cp -r /o/in "/tmp/Été à deux"
    export HOME=/tmp/home XDG_RUNTIME_DIR=/tmp SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy WIPEOUT_ARGS="--drive|3,0,2|--script|/o/script" WIPEOUT_TEST_VIDEO=x11 WIPEOUT_TEST_SCRIPT=/o/script-; mkdir $HOME; xvfb-run -a AppDir/usr/bin/launcher-test /o "/tmp/Été à deux" /files /o/in/good-installed/WIPEOUT/cd/WipeO.bin; exit $?' < $WORK/linux/test.tar
else
  d="$o/Wipeout à deux"; ditto "$WORK/package/Wipeout for Windows" $d; cp $WORK/win-launcher/launcher-test.exe $d/; script "Z:$o"
  CX=${CROSSOVER:-/Applications/CrossOver.app}/Contents/SharedSupport/CrossOver; export CX_ROOT=$CX WINEPREFIX=$o/wine WINEDEBUG=-all WINEDLLOVERRIDES="mscoree,mshtml=;winemenubuilder.exe=d"; mkdir $WINEPREFIX
  for i in Audio:; do $CX/bin/wineloader reg add 'HKCU\Software\Wine\Drivers' /v ${i%%:*} /d "${i#*:}" /f >/dev/null 2>&1; done     # no sound; all windows stay hidden
  WIPEOUT_ARGS="--drive|3,0,2|--script|Z:$o/script" WIPEOUT_TEST_VIDEO=windows WIPEOUT_TEST_SCRIPT="Z:$o/script-" $CX/bin/wineloader "$d/launcher-test.exe" "Z:$o" "Z:$o/in" "Z:$FILES" "Z:$DISC/WipeO.bin"
fi
