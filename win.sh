#!/bin/zsh
# Cross-compile the Windows version on this Mac, into "Wipeout for Windows/" and a zip of it.
# Needs: Homebrew mingw-w64, and SDL3's MinGW development files unpacked in win/sdl3 (x86_64 part of SDL3-devel-3.4.18-mingw.tar.gz).
set -e
cd "${0:A:h}"
[[ -f extracted/WIPEGAME.EXE ]] || python3 -I tools/iso_extract.py CD/WipeO.bin extracted >/dev/null
python3 tools/recomp.py extracted/WIPEGAME.EXE gen extra_entries.txt >/dev/null
python3 tools/recomp.py extracted/MOVIE.EXE gen >/dev/null  # lists data bytes it skipped: harmless
OUT=${WIPEOUT_OUT:-/path/to/games/RECOMP}   # where finished builds go
[[ -d $OUT ]] || { echo "$OUT is not there (drive not connected?); set WIPEOUT_OUT to build elsewhere"; exit 1; }
CC=x86_64-w64-mingw32-gcc O=build/win; mkdir -p $O
COMMON=(-std=gnu11 -D__USE_MINGW_ANSI_STDIO=1 -Iruntime -Igen -Iwin/sdl3/include)
# generated code: same options as the Mac build
GENCC=($CC $COMMON -O2 -w -fno-strict-aliasing -fno-delete-null-pointer-checks -fwrapv)
for f in gen/*.c; do o=$O/${f:t:r}.o; [[ $o -nt $f && $o -nt runtime/cpu.h ]] || print -r -- "$f"; done | xargs -P 10 -n 1 -- zsh -c 'f=${@[-1]}; "${@[1,-2]}" -c $f -o '$O'/${f:t:r}.o' cc $GENCC
for f in runtime/*.c; do $CC $COMMON -O2 -fno-strict-aliasing -c $f -o $O/rt_$(basename $f .c).o; done
x86_64-w64-mingw32-windres -I win win/app.rc -O coff -o $O/app.res
$CC -o $O/Wipeout.exe $O/*.o $O/app.res win/sdl3/lib/libSDL3.dll.a -lwinmm -mwindows -static -Wl,--stack,67108864 -s
D="$OUT/Wipeout for Windows"; rm -rf $D; mkdir -p $D/CD $D/gen
cp $O/Wipeout.exe win/sdl3/bin/SDL3.dll $D/; cp win/sdl3/LICENSE.txt $D/SDL3-LICENSE.txt
ditto extracted $D/extracted; cp CD/WipeO.bin CD/WipeO.cue $D/CD/; cp gen/*.bin $D/gen/
cat > $D/README.txt <<R
Wipeout (DOS, 1995), recompiled for 64-bit Windows 10 or 11.

Start Wipeout.exe. Keep the folder together: the game files sit beside it.
Saves and settings go to the "save" folder here, and a log to wipeout.log.
Arrow keys + Enter pick the screen shape at launch; Up/Down switch 2x resolution.
Thrust is Shift (or Ctrl), fire Alt, airbrakes Z and X, view Tab, pause P. Alt+Enter: full screen.
Gamepads work, with rumble. Windows may warn that the program is not signed: More info, then Run anyway.

This folder contains the game itself: keep it to yourself.
R
rm -f "$D.zip"; ditto -c -k --keepParent $D "$D.zip"
echo "built $D.zip"
