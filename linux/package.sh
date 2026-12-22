#!/bin/bash
# Runs inside the container: project files come in as a tar on stdin, the AppImage goes out on stdout, messages to stderr.
set -e; exec 3>&1 1>&2
mkdir /w; cd /w; cat > /in.tar; cmake -E tar xf /in.tar; rm /in.tar   # not tar: see Dockerfile
cmake -S . -B b -G Ninja -DGEN_DIR=/w/gen >/dev/null; ninja -C b | tail -1
A=/w/AppDir; mkdir -p $A/usr/bin $A/usr/share/wipeout/{gen,CD}
cp b/wipeout $A/usr/bin/; cp gen/{game,movie}.bin $A/usr/share/wipeout/gen/; cp CD/WipeO.{bin,cue} $A/usr/share/wipeout/CD/
cp -r extracted $A/usr/share/wipeout/; rm -f $A/usr/share/wipeout/extracted/.done
cp /usr/local/share/SDL3-LICENSE.txt $A/usr/share/wipeout/
cp linux/wipeout.desktop wipeout.png $A/; cp wipeout.png $A/.DirIcon; desktop-file-validate $A/wipeout.desktop
ln -s usr/bin/wipeout $A/AppRun; chmod -R a+rX $A; chmod 755 $A/usr/bin/wipeout
echo "needs: $(ldd b/wipeout | awk '{print $1}' | xargs)"
mksquashfs $A fs -root-owned -noappend -comp zstd -Xcompression-level 15 -quiet -no-progress
cat /usr/local/share/runtime fs >&3
