#!/bin/bash
# Runs inside the container: project files come in as a tar on stdin, the AppImage goes out on stdout, messages to stderr.
set -e; exec 3>&1 1>&2
mkdir /w; cd /w; cat > /in.tar; cmake -E tar xf /in.tar; rm /in.tar   # not tar: see Dockerfile
built() { ninja -C $1 > log || { grep -m9 -A3 "error" log; exit 1; }; tail -1 log; }
cmake -S . -B b -G Ninja -DGEN_DIR=/w/gen >/dev/null; built b
[[ $1 != editor ]] || { cmake -S editor-pc -B e -G Ninja >/dev/null; built e; }
A=/w/AppDir; S=$A/usr/share/wipeout; mkdir -p $A/usr/bin $S
cp b/wipeout $A/usr/bin/
cp /usr/local/share/SDL3-LICENSE.txt $S/; cp LICENSE $S/LICENSE.txt
if [[ $1 == editor ]]; then # the engine sits elsewhere, so that it does not take the game's own save folder
  run=editor; cp -r extracted $S/; rm -f $S/extracted/.done; mkdir $S/CD; cp CD/WipeO.{bin,cue} $S/CD/; cp linux/editor.desktop $A/; mkdir -p $A/usr/lib/wipeout $A/usr/share/wipeout/examples; mv $A/usr/bin/wipeout $A/usr/lib/wipeout/engine; cp e/editor $A/usr/bin/
  cp editor-pc/ui.ttf $A/usr/share/wipeout/; cp editor-pc/ui-LICENSE.txt $A/usr/share/wipeout/; cp tracks/*.wipetrack $A/usr/share/wipeout/examples/; cp editor-pc/imgui/LICENSE.txt $A/usr/share/wipeout/ImGui-LICENSE.txt
  WIPEOUT_FILES=/w/extracted e/editor --selftest; echo "editor needs: $(ldd e/editor | awk '{print $1}' | xargs)"
else
  for g in 2097 xl; do cmake -S xl -B x$g -G Ninja -DGAME=$g -DGEN_DIR=/w/gen-$g >/dev/null; built x$g; cp x$g/wipeout-$g $A/usr/bin/; done
  run=launcher; cmake -S launcher-pc -B l -G Ninja >/dev/null; built l; cp l/launcher $A/usr/bin/; cp -r launcher $S/; cp linux/wipeout.desktop recomplauncher.json $A/; echo "launcher needs: $(ldd l/launcher | awk '{print $1}' | xargs)"
  if [[ $1 == test ]]; then cp l/launcher-test $A/usr/bin/; cmake -E tar cf /t.tar AppDir; cat /t.tar >&3; exit; fi # tests/launcher-pc.sh
fi
[[ $1 == editor || -z $(find $A -type f \( -iname '*.bin' -o -iname '*.cue' -o -iname '*.exe' -o -iname '*.wad' -o -iname '*.prm' \)) ]] || { echo "game files in the package"; exit 1; }
cp wipeout.png $A/; cp wipeout.png $A/.DirIcon; desktop-file-validate $A/*.desktop
ln -s usr/bin/$run $A/AppRun; chmod -R a+rX $A; for f in $(find $A -type f -perm -100 -path "*/usr/*") $A/usr/bin/*; do v=$(objdump -T $f 2>/dev/null | grep -o "GLIBC_2\.[0-9]*" | sort -Vu | tail -1); echo "${f##*/}: $v"; [[ $(printf "%s\n" GLIBC_2.35 $v | sort -V | tail -1) == GLIBC_2.35 ]]; done; chmod 755 $A/usr/bin/* $A/usr/lib/wipeout/engine 2>/dev/null || true
echo "needs: $(ldd b/wipeout | awk '{print $1}' | xargs)"
mksquashfs $A fs -root-owned -noappend -comp zstd -Xcompression-level 15 -quiet -no-progress
cat /usr/local/share/runtime fs >&3
