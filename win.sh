#!/bin/zsh
# Cross-compile the Windows version on this Mac, into "Wipeout for Windows.zip". "./win.sh editor" makes "Wipeout Track Editor for Windows.zip" instead.
# Needs: Homebrew mingw-w64, and SDL3's MinGW development files unpacked in win/sdl3 (x86_64 part of SDL3-devel-3.4.18-mingw.tar.gz).
set -e
cd "${0:A:h}"; source tools/common.sh
need_out _WINDOWS; generate
B=$WORK/win
cmake -S . -B $B -DGEN_DIR=$GEN -DCMAKE_SYSTEM_NAME=Windows -DCMAKE_SYSTEM_PROCESSOR=x86_64 -DCMAKE_C_COMPILER=x86_64-w64-mingw32-gcc -DCMAKE_RC_COMPILER=x86_64-w64-mingw32-windres >/dev/null
cmake --build $B -j
N=Wipeout; [[ $1 == editor ]] && N="Wipeout Track Editor"
D="$WORK/package/$N for Windows"; rm -rf $D; mkdir -p $D/CD $D/gen
cp $B/Wipeout.exe win/sdl3/bin/SDL3.dll $D/; cp win/sdl3/LICENSE.txt $D/SDL3-LICENSE.txt
ditto $FILES $D/extracted; rm $D/extracted/.done; cp CD/WipeO.bin CD/WipeO.cue $D/CD/; cp $GEN/{game,movie}.bin $D/gen/
if [[ $1 == editor ]]; then
E=$WORK/win-editor; cmake -S editor-pc -B $E -DCMAKE_SYSTEM_NAME=Windows -DCMAKE_SYSTEM_PROCESSOR=x86_64 -DCMAKE_CXX_COMPILER=x86_64-w64-mingw32-g++ -DCMAKE_RC_COMPILER=x86_64-w64-mingw32-windres >/dev/null
cmake --build $E -j; cp $E/"Wipeout Track Editor.exe" editor-pc/ui.ttf $D/; mkdir $D/examples; cp tracks/*.wipetrack $D/examples/; cp editor-pc/imgui/LICENSE.txt $D/ImGui-LICENSE.txt; cp editor-pc/ui-LICENSE.txt $D/
cat > $D/README.txt <<R
Wipeout Track Editor, for 64-bit Windows 10 or 11 with OpenGL 3.2.

Start "Wipeout Track Editor.exe". Keep the folder together: the game files sit beside it.
Reshape one of the seven circuits or build a new one. Tracks are .wipetrack files, the same as the Mac and Linux editors use;
drop one on the window, or on the program, to open it. File > Open Example has Spa-Francorchamps.
Test Drive races your track in the real game (Wipeout.exe here, with its own "save" folder). Esc ends the race.
Windows may warn that the program is not signed: More info, then Run anyway.

This folder contains the game itself: keep it to yourself.
R
else
cat > $D/README.txt <<R
Wipeout (DOS, 1995), recompiled for 64-bit Windows 10 or 11.

Start Wipeout.exe. Keep the folder together: the game files sit beside it.
Saves and settings go to the "save" folder here, and a log to wipeout.log.
Arrow keys + Enter pick the screen shape at launch; Up/Down switch 2x resolution.
Thrust is Shift (or Ctrl), fire Alt, airbrakes Z and X, view Tab, pause P. Alt+Enter: full screen.
Gamepads work, with rumble. Windows may warn that the program is not signed: More info, then Run anyway.

This folder contains the game itself: keep it to yourself.
R
fi
Z="$OUT/$N for Windows.zip"; rm -f $Z; ditto -c -k --keepParent $D $Z
echo "built $Z"
