#!/bin/zsh
# Runs from the work folder, with the disc and save/ linked into it. Give --script and shot files as full paths.
cd "${0:A:h}"; source tools/common.sh
[[ -x $WORK/build/wipeout && -f $FILES/.done ]] || ./build.sh || exit 1
mkdir -p save; ln -sfn $DISC $WORK/CD; ln -sfn $PWD/save $WORK/save
exec $WORK/build/wipeout --root $WORK "$@"
