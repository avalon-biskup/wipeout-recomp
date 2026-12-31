# Shared by build.sh, win.sh, app.sh and play.sh (sourced from the project folder).
# Generated files live outside the project: a synced folder uploads every build and can take files offline.
WORK=${WIPEOUT_WORK:-$HOME/Library/Caches/wipeout-recomp}
GEN=$WORK/gen
FILES=$WORK/extracted                           # the game's files, from the disc image
# Where finished builds go: need_out /Wipeout (macOS), _LINUX or _WINDOWS sets OUT to $BUILDS/Wipeout, $BUILDS_LINUX...
# local.sh (not in git) can set BUILDS for this computer; without it they go to $WORK/RECOMP...
[[ -f local.sh ]] && source ./local.sh
DISC=${DISC:-$PWD/CD}                           # WipeO.bin and WipeO.cue; local.sh can name another folder
need_out() {
  OUT=${WIPEOUT_OUT:-${BUILDS:-$WORK/RECOMP}$1}
  [[ -n $WIPEOUT_OUT$BUILDS ]] || mkdir -p $OUT
  [[ -d $OUT ]] || { echo "$OUT is not there (drive not connected?); set WIPEOUT_OUT to build elsewhere"; exit 1; }
}
# disc image -> extracted files -> generated C. Skipped when nothing it depends on has changed.
generate() {
  [[ -f $FILES/.done ]] || { python3 -I tools/iso_extract.py $DISC/WipeO.bin $FILES >/dev/null; touch $FILES/.done; }
  local key=$(shasum $FILES/{WIPEGAME,MOVIE}.EXE tools/{recomp,le}.py extra_entries.txt)
  [[ -f $GEN/game_table.c && -f $GEN/movie_table.c && -f $GEN/.key && $(<$GEN/.key) == $key ]] && return
  mkdir -p $GEN; rm -f $GEN/.key
  python3 tools/recomp.py $FILES/WIPEGAME.EXE $GEN extra_entries.txt
  python3 tools/recomp.py $FILES/MOVIE.EXE $GEN
  print -r -- $key > $GEN/.key
}
known_programs() { known_program $FILES/WIPEGAME.EXE $1; known_program $FILES/MOVIE.EXE $1; }
# Wipeout 2097 and XL (xl/): their programs come from the discs that local.sh names in DISC_2097 and DISC_XL (.zip, .bin or .iso).
XL=$WORK/xl
XL_GAMES=(2097 xl)
generate_xl() {
  local g disc key; for g in $XL_GAMES; do
    disc=$DISC_2097; [[ $g == xl ]] && disc=$DISC_XL;
    [[ -f $XL/$g.exe ]] || { [[ -f $disc ]] || { echo "set DISC_2097 and DISC_XL in local.sh to the discs of Wipeout 2097 and XL"; exit 1; }; mkdir -p $XL; python3 -I xl/tools/program.py $disc $XL/$g.exe; }
    known_program $XL/$g.exe launcher/GameData.swift launcher-pc/gamedata.cpp
    key=$(shasum $XL/$g.exe xl/tools/{recomp,analyze}.py xl/games/$g.patches)
    [[ -f $XL/gen-$g/.key && $(<$XL/gen-$g/.key) == $key ]] && continue
    rm -rf $XL/gen-$g; mkdir -p $XL/gen-$g; python3 xl/tools/recomp.py $XL/$g.exe $XL/gen-$g --patches xl/games/$g.patches >/dev/null; print -r -- $key > $XL/gen-$g/.key
  done
}
# The programs a launcher accepts must be the ones the engine is made from: known_program FILE LAUNCHER_SOURCES...
known_program() { local s=$(shasum -a 256 $1 | cut -c1-64) f; for f in ${@:2}; do grep -q $s $f || { echo "$1 is not the version $f accepts"; exit 1; }; done; }
# No package that is given to others may hold a game's own files: only_ours FOLDER
only_ours() { local f=$(find $1 -type f \( -iname '*.bin' -o -iname '*.cue' -o -iname '*.iso' -o -iname 'wipegame*' -o -iname 'movie.*' -o -iname 'd3d*' -o -iname '*.wad' -o -iname '*.prm' -o -iname '*.cdda' \)); [[ -z $f ]] || { echo "game files in the package: $f"; exit 1; }; }
# What the Windows and Linux launcher needs beside it, into folder $1.
launcher_files() {
  mkdir -p $1; cp launcher-pc/fonts/*.ttf $1/; cp launcher-pc/fonts/OFL.txt $1/Roboto-LICENSE.txt; cp launcher-pc/miniz/LICENSE $1/miniz-LICENSE.txt
  local h; for h in header header-2097 header-xl; do sips -s format png app/$h.jpg --out $1/$h.png >/dev/null; done; sips -s format png -z 256 256 app/AppIcon.icns --out $1/icon.png >/dev/null
}
