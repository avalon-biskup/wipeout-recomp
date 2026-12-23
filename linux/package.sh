#!/bin/bash
# Runs inside the container: project files come in as a tar on stdin, the AppImage goes out on stdout, messages to stderr.
set -e; exec 3>&1 1>&2
mkdir /w; cd /w; cat > /in.tar; cmake -E tar xf /in.tar; rm /in.tar   # not tar: see Dockerfile
cmake -S . -B b -G Ninja -DGEN_DIR=/w/gen >/dev/null; ninja -C b | tail -1
[[ $1 != editor ]] || { cmake -S editor-pc -B e -G Ninja >/dev/null; ninja -C e | tail -1; }
A=/w/AppDir; mkdir -p $A/usr/bin $A/usr/share/wipeout/{gen,CD}
cp b/wipeout $A/usr/bin/; cp gen/{game,movie}.bin $A/usr/share/wipeout/gen/; cp CD/WipeO.{bin,cue} $A/usr/share/wipeout/CD/
cp -r extracted $A/usr/share/wipeout/; rm -f $A/usr/share/wipeout/extracted/.done
cp /usr/local/share/SDL3-LICENSE.txt $A/usr/share/wipeout/
run=wipeout
if [[ $1 == editor ]]; then # the engine sits elsewhere, so that it does not take the game's own save folder
  run=editor; cp linux/editor.desktop $A/; mkdir -p $A/usr/lib/wipeout $A/usr/share/wipeout/examples; mv $A/usr/bin/wipeout $A/usr/lib/wipeout/engine; cp e/editor $A/usr/bin/
  cp editor-pc/ui.ttf $A/usr/share/wipeout/; cp editor-pc/ui-LICENSE.txt $A/usr/share/wipeout/; cp tracks/*.wipetrack $A/usr/share/wipeout/examples/; cp editor-pc/imgui/LICENSE.txt $A/usr/share/wipeout/ImGui-LICENSE.txt
  WIPEOUT_FILES=/w/extracted e/editor --selftest; echo "editor needs: $(ldd e/editor | awk '{print $1}' | xargs)"
else cp linux/wipeout.desktop $A/; fi
cp wipeout.png $A/; cp wipeout.png $A/.DirIcon; desktop-file-validate $A/*.desktop
ln -s usr/bin/$run $A/AppRun; chmod -R a+rX $A; chmod 755 $A/usr/bin/* $A/usr/lib/wipeout/engine 2>/dev/null || true
echo "needs: $(ldd b/wipeout | awk '{print $1}' | xargs)"
mksquashfs $A fs -root-owned -noappend -comp zstd -Xcompression-level 15 -quiet -no-progress
cat /usr/local/share/runtime fs >&3
