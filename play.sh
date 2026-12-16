#!/bin/zsh
cd "${0:A:h}"
[[ -x build/wipeout ]] || ./build.sh
exec ./build/wipeout "$@"
