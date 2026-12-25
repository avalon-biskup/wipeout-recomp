# Shared by build.sh, win.sh, app.sh and play.sh (sourced from the project folder).
# Generated files live outside the project: a synced folder uploads every build and can take files offline.
WORK=${WIPEOUT_WORK:-$HOME/Library/Caches/wipeout-recomp}
GEN=$WORK/gen
FILES=$WORK/extracted                           # the game's files, from the disc image
# Where finished builds go: need_out /Wipeout (macOS), _LINUX or _WINDOWS sets OUT to $BUILDS/Wipeout, $BUILDS_LINUX...
# local.sh (not in git) can set BUILDS for this computer; without it they go to $WORK/RECOMP...
[[ -f local.sh ]] && source ./local.sh
need_out() {
  OUT=${WIPEOUT_OUT:-${BUILDS:-$WORK/RECOMP}$1}
  [[ -n $WIPEOUT_OUT$BUILDS ]] || mkdir -p $OUT
  [[ -d $OUT ]] || { echo "$OUT is not there (drive not connected?); set WIPEOUT_OUT to build elsewhere"; exit 1; }
}
# disc image -> extracted files -> generated C. Skipped when nothing it depends on has changed.
generate() {
  [[ -f $FILES/.done ]] || { python3 -I tools/iso_extract.py CD/WipeO.bin $FILES >/dev/null; touch $FILES/.done; }
  local key=$(shasum $FILES/{WIPEGAME,MOVIE}.EXE tools/{recomp,le}.py extra_entries.txt)
  [[ -f $GEN/game.bin && -f $GEN/movie.bin && -f $GEN/.key && $(<$GEN/.key) == $key ]] && return
  mkdir -p $GEN; rm -f $GEN/.key
  python3 tools/recomp.py $FILES/WIPEGAME.EXE $GEN extra_entries.txt
  python3 tools/recomp.py $FILES/MOVIE.EXE $GEN
  print -r -- $key > $GEN/.key
}
