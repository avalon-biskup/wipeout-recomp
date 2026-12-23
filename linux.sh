#!/bin/zsh
# Build Wipeout-x86_64.AppImage for 64-bit Linux (made for Ubuntu 26.04), game data and SDL3 included. "./linux.sh editor" makes Wipeout_Track_Editor-x86_64.AppImage instead. Needs Docker, able to run linux/amd64.
set -e
cd "${0:A:h}"; source tools/common.sh
need_out _LINUX; generate
docker build --platform linux/amd64 -q -t wipeout-linux - < linux/Dockerfile >/dev/null
L=$WORK/linux; mkdir -p $L; N=Wipeout icon=AppIcon; [[ $1 == editor ]] && N=Wipeout_Track_Editor icon=EditorIcon
sips -s format png -z 256 256 app/$icon.icns --out $L/wipeout.png >/dev/null
A="$OUT/$N-x86_64.AppImage"
COPYFILE_DISABLE=1 tar --no-xattrs --exclude .DS_Store -cf - CMakeLists.txt runtime linux editor-pc tracks CD -C $WORK gen extracted -C $L wipeout.png |
  docker run --rm -i --platform linux/amd64 wipeout-linux bash -c "$(<linux/package.sh)" - $1 > $L/new
[[ -s $L/new ]]; chmod 755 $L/new; mv $L/new "$A"
echo "built $A"
