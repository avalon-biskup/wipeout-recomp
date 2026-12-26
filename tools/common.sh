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
  [[ -f $GEN/game.bin && -f $GEN/movie.bin && -f $GEN/.key && $(<$GEN/.key) == $key ]] && return
  mkdir -p $GEN; rm -f $GEN/.key
  python3 tools/recomp.py $FILES/WIPEGAME.EXE $GEN extra_entries.txt
  python3 tools/recomp.py $FILES/MOVIE.EXE $GEN
  print -r -- $key > $GEN/.key
}
# The programs a launcher accepts must be the ones the engine is made from.
known_programs() {
  local p; for p in WIPEGAME MOVIE; do grep -q $(shasum -a 256 $FILES/$p.EXE | cut -c1-64) $1 || { echo "$p.EXE is not the version $1 accepts"; exit 1; }; done
}
# What the Windows and Linux launcher needs beside it, into folder $1.
launcher_files() {
  mkdir -p $1; cp launcher-pc/fonts/*.ttf $1/; cp launcher-pc/fonts/OFL.txt $1/Roboto-LICENSE.txt; cp launcher-pc/miniz/LICENSE $1/miniz-LICENSE.txt
  sips -s format png app/header.jpg --out $1/header.png >/dev/null; sips -s format png -z 256 256 app/AppIcon.icns --out $1/icon.png >/dev/null
}
