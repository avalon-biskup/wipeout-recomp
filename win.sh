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
D="$WORK/package/$N for Windows"; rm -rf $D; mkdir -p $D/gen
cp win/sdl3/bin/SDL3.dll $D/; cp win/sdl3/LICENSE.txt $D/SDL3-LICENSE.txt; cp LICENSE $D/LICENSE.txt; cp $GEN/{game,movie}.bin $D/gen/
if [[ $1 == editor ]]; then
mkdir $D/CD; cp $B/Wipeout.exe $D/; ditto $FILES $D/extracted; rm $D/extracted/.done; cp $DISC/WipeO.bin $DISC/WipeO.cue $D/CD/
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
known_programs launcher-pc/gamedata.cpp; generate_xl
for g in $XL_GAMES; do cmake -S xl -B $XL/win-$g -G Ninja -DGAME=$g -DGEN_DIR=$XL/gen-$g -DCMAKE_SYSTEM_NAME=Windows -DCMAKE_SYSTEM_PROCESSOR=x86_64 -DCMAKE_C_COMPILER=x86_64-w64-mingw32-gcc >/dev/null; cmake --build $XL/win-$g | tail -1; cp $XL/win-$g/wipeout-$g.exe $D/engine-$g.exe; done
E=$WORK/win-launcher; cmake -S launcher-pc -B $E -DCMAKE_SYSTEM_NAME=Windows -DCMAKE_SYSTEM_PROCESSOR=x86_64 -DCMAKE_C_COMPILER=x86_64-w64-mingw32-gcc -DCMAKE_CXX_COMPILER=x86_64-w64-mingw32-g++ -DCMAKE_RC_COMPILER=x86_64-w64-mingw32-windres >/dev/null
cmake --build $E -j; cp $E/launcher.exe $D/Wipeout.exe; cp $B/Wipeout.exe $D/engine.exe; launcher_files $D/launcher; cp recomplauncher.json $D/
cat > $D/README.txt <<R
Wipeout (DOS, 1995), Wipeout 2097 and Wipeout XL (Windows, 1997), recompiled for 64-bit Windows 10 or 11.

Unpack the whole folder to a place of your own (not Program Files), then start Wipeout.exe.
Choose the game at the top; Wipeout 2097 and Wipeout XL are the same game, and either will do. The first time, each asks for your copy of it: the CD image (.cue with its .bin), a .zip
of it such as Redump's or eXoDOS's, or the folder where the game is installed. Choose it, or drop it on the window. It is copied into
this folder (about 550 MB a game). The first Wipeout checks for its original CD with its music, so an .iso or the game's files alone
are not enough; 2097 and XL also run from those, but without music. 2097 and XL need OpenGL 3.2.

If you had the earlier version: unpack this one over it, or copy its "save", "extracted" and "CD" folders here.
Settings and the first game's saves are in the "save" folder, the others' in "2097\save" and "xl\save"; the log is wipeout.log.
First game: thrust is Shift (or Ctrl), fire Alt, airbrakes Z and X, view Tab, pause P. 2097 and XL: their Options menu shows and
changes the keys. Alt+Enter: full screen. Gamepads work; in the launcher you pick one and choose what its buttons do. Windows may warn that the program is not signed: More info, then Run anyway.

This project's own code: GPL v3, see LICENSE.txt; source at github.com/avalon-biskup/wipeout-recomp. The games and their artwork belong to their owners.
R
fi
Z="$OUT/$N for Windows.zip"; rm -f $Z; ditto -c -k --norsrc --noextattr --keepParent $D $Z
echo "built $Z"
