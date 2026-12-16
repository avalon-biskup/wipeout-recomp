#!/bin/zsh
# Runs from the work folder, with CD and save linked to the ones here. Give --script and shot files as full paths.
cd "${0:A:h}"; source tools/common.sh
[[ -x $WORK/build/wipeout && -f $FILES/.done ]] || ./build.sh || exit 1
mkdir -p save; for d in CD save; do ln -sfn $PWD/$d $WORK/$d; done
exec $WORK/build/wipeout --root $WORK "$@"
