#!/bin/zsh
# ./release.sh 1.2.0: the finished builds of app.sh, win.sh and linux.sh under the names a GitHub release needs, each with recomplauncher.json, in $WORK/release. Builds and publishes nothing.
set -e
cd "${0:A:h}"; source tools/common.sh; v=${1:?version, such as 1.2.0}
R=$WORK/release; rm -rf "${R:?}"; mkdir -p $R/mac
need_out ""; ditto $OUT/Wipeout.app $R/mac/Wipeout.app; cp recomplauncher.json $R/mac/; ditto -c -k --norsrc --noextattr $R/mac $R/Wipeout-$v-macos-arm64.zip; rm -r $R/mac
need_out _WINDOWS; cp "$OUT/Wipeout for Windows.zip" $R/Wipeout-$v-Windows-x64.zip
need_out _LINUX; cp $OUT/Wipeout-x86_64.AppImage $R/Wipeout-$v-Linux-x86_64.AppImage
for z in $R/*.zip; do n=$(zipinfo -1 $z | grep -m1 -E '^([^/]*/)?recomplauncher.json$') && unzip -p $z "$n" | cmp - recomplauncher.json || { echo "$z has no current recomplauncher.json: build it again"; exit 1; }; done
ls -l $R
