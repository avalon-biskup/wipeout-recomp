#!/bin/zsh
# Cross-compile the Windows version on this Mac, into "Wipeout for Windows.zip".
# Needs: Homebrew mingw-w64, and SDL3's MinGW development files unpacked in win/sdl3 (x86_64 part of SDL3-devel-3.4.18-mingw.tar.gz).
set -e
cd "${0:A:h}"; source tools/common.sh
need_out _WINDOWS; generate
B=$WORK/win
cmake -S . -B $B -DGEN_DIR=$GEN -DCMAKE_SYSTEM_NAME=Windows -DCMAKE_SYSTEM_PROCESSOR=x86_64 -DCMAKE_C_COMPILER=x86_64-w64-mingw32-gcc -DCMAKE_RC_COMPILER=x86_64-w64-mingw32-windres >/dev/null
cmake --build $B -j
D="$WORK/package/Wipeout for Windows"; rm -rf $D; mkdir -p $D/CD $D/gen
cp $B/Wipeout.exe win/sdl3/bin/SDL3.dll $D/; cp win/sdl3/LICENSE.txt $D/SDL3-LICENSE.txt
ditto $FILES $D/extracted; rm $D/extracted/.done; cp CD/WipeO.bin CD/WipeO.cue $D/CD/; cp $GEN/{game,movie}.bin $D/gen/
cat > $D/README.txt <<R
Wipeout (DOS, 1995), recompiled for 64-bit Windows 10 or 11.

Start Wipeout.exe. Keep the folder together: the game files sit beside it.
Saves and settings go to the "save" folder here, and a log to wipeout.log.
Arrow keys + Enter pick the screen shape at launch; Up/Down switch 2x resolution.
Thrust is Shift (or Ctrl), fire Alt, airbrakes Z and X, view Tab, pause P. Alt+Enter: full screen.
Gamepads work, with rumble. Windows may warn that the program is not signed: More info, then Run anyway.

This folder contains the game itself: keep it to yourself.
R
Z="$OUT/Wipeout for Windows.zip"; rm -f $Z; ditto -c -k --keepParent $D $Z
echo "built $Z"
